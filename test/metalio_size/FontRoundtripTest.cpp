#include <EpdFontData.h>
#include <zlib.h>

#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

namespace original {
#include <builtinFonts/ubuntu_12_regular_2bit.h>
#include <builtinFonts/ubuntu_15_regular_2bit.h>
#include <builtinFonts/ubuntu_15_bold_2bit.h>
#include <builtinFonts/ubuntu_18_regular_2bit.h>
#include <builtinFonts/ubuntu_18_bold_2bit.h>
}
namespace compressed {
#include <metalio_ui_fonts/ubuntu_12_regular_2bit.h>
#include <metalio_ui_fonts/ubuntu_15_regular_2bit.h>
#include <metalio_ui_fonts/ubuntu_15_bold_2bit.h>
#include <metalio_ui_fonts/ubuntu_18_regular_2bit.h>
#include <metalio_ui_fonts/ubuntu_18_bold_2bit.h>
}

static void verify(const EpdFontData& before, const EpdFontData& after) {
  assert(before.is2Bit && after.is2Bit && !before.groups && after.groups);
  assert(before.advanceY == after.advanceY && before.ascender == after.ascender &&
         before.descender == after.descender);
  assert(before.intervalCount == after.intervalCount);
  uint32_t expectedGlyphs = 0;
  for (uint32_t i = 0; i < before.intervalCount; ++i) {
    const auto& a = before.intervals[i];
    const auto& b = after.intervals[i];
    assert(a.first == b.first && a.last == b.last && a.offset == b.offset);
    expectedGlyphs += a.last - a.first + 1;
  }
  assert(before.kernLeftEntryCount == after.kernLeftEntryCount &&
         before.kernRightEntryCount == after.kernRightEntryCount &&
         before.kernLeftClassCount == after.kernLeftClassCount &&
         before.kernRightClassCount == after.kernRightClassCount);
  assert(std::memcmp(before.kernLeftCodepoints, after.kernLeftCodepoints,
                     before.kernLeftEntryCount * sizeof(uint16_t)) == 0);
  assert(std::memcmp(before.kernRightCodepoints, after.kernRightCodepoints,
                     before.kernRightEntryCount * sizeof(uint16_t)) == 0);
  assert(std::memcmp(before.kernLeftClassIds, after.kernLeftClassIds, before.kernLeftEntryCount) == 0);
  assert(std::memcmp(before.kernRightClassIds, after.kernRightClassIds, before.kernRightEntryCount) == 0);
  assert(std::memcmp(before.kernRowOffsets, after.kernRowOffsets,
                     (before.kernLeftClassCount + 1) * sizeof(uint16_t)) == 0);
  const auto entries = before.kernRowOffsets[before.kernLeftClassCount];
  assert(std::memcmp(before.kernSparseCols, after.kernSparseCols, entries) == 0);
  assert(std::memcmp(before.kernSparseValues, after.kernSparseValues, entries) == 0);
  assert(before.ligaturePairCount == after.ligaturePairCount);
  assert(std::memcmp(before.ligaturePairs, after.ligaturePairs,
                     before.ligaturePairCount * sizeof(EpdLigaturePair)) == 0);

  uint32_t nextGlyph = 0;
  for (uint16_t i = 0; i < after.groupCount; ++i) {
    const auto& group = after.groups[i];
    assert(group.firstGlyphIndex == nextGlyph && group.uncompressedSize <= 16384);
    std::vector<uint8_t> decoded(group.uncompressedSize);
    z_stream stream{};
    stream.next_in = const_cast<Bytef*>(after.bitmap + group.compressedOffset);
    stream.avail_in = group.compressedSize;
    stream.next_out = decoded.data();
    stream.avail_out = decoded.size();
    assert(inflateInit2(&stream, -15) == Z_OK);
    assert(inflate(&stream, Z_FINISH) == Z_STREAM_END);
    assert(stream.total_out == decoded.size() && stream.total_in == group.compressedSize);
    assert(inflateEnd(&stream) == Z_OK);
    size_t cursor = 0;
    for (uint16_t j = 0; j < group.glyphCount; ++j, ++nextGlyph) {
      EpdGlyph scratchA{}, scratchB{};
      const auto& a = before.glyphAt(nextGlyph, scratchA);
      const auto& b = after.glyphAt(nextGlyph, scratchB);
      assert(a.width == b.width && a.height == b.height && a.advanceX == b.advanceX &&
             a.left == b.left && a.top == b.top && a.dataLength == b.dataLength);
      const size_t stride = (b.width + 3) / 4;
      std::vector<uint8_t> packed(b.dataLength, 0);
      assert(cursor + stride * b.height <= decoded.size());
      for (size_t y = 0; y < b.height; ++y) {
        for (size_t x = 0; x < b.width; ++x) {
          const size_t pixel = y * b.width + x;
          const auto value = (decoded[cursor + y * stride + x / 4] >> (6 - 2 * (x % 4))) & 3;
          packed[pixel / 4] |= value << (6 - 2 * (pixel % 4));
        }
      }
      if (!packed.empty()) {
        assert(std::memcmp(packed.data(), before.bitmap + a.dataOffset, packed.size()) == 0);
      }
      cursor += stride * b.height;
    }
    assert(cursor == decoded.size());
  }
  assert(nextGlyph == expectedGlyphs);
  std::cout << nextGlyph << " glyphs, metrics, Unicode map, kerning and ligatures verified\n";
}

int main() {
  verify(original::ubuntu_12_regular_2bit, compressed::ubuntu_12_regular_2bit);
  verify(original::ubuntu_15_regular_2bit, compressed::ubuntu_15_regular_2bit);
  verify(original::ubuntu_15_bold_2bit, compressed::ubuntu_15_bold_2bit);
  verify(original::ubuntu_18_regular_2bit, compressed::ubuntu_18_regular_2bit);
  verify(original::ubuntu_18_bold_2bit, compressed::ubuntu_18_bold_2bit);
}
