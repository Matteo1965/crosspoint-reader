#include "Mp3Metadata.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

using Bytes = std::vector<uint8_t>;
using namespace Mp3Metadata;

namespace {
void appendBytes(Bytes& dest, const Bytes& src) { dest.insert(dest.end(), src.begin(), src.end()); }
Bytes encoded(uint32_t value, size_t count, unsigned bits) {
  Bytes out(count);
  for (size_t i = count; i > 0; --i) {
    out[i - 1] = static_cast<uint8_t>(value & ((1u << bits) - 1));
    value >>= bits;
  }
  return out;
}
void frame(Bytes& dest, const char* id, const Bytes& body, uint8_t version, uint8_t flags = 0) {
  dest.insert(dest.end(), id, id + (version == 2 ? 3 : 4));
  appendBytes(dest, encoded(body.size(), version == 2 ? 3 : 4, version == 4 ? 7 : 8));
  if (version >= 3) appendBytes(dest, {0, flags});
  appendBytes(dest, body);
}
Bytes tag(const Bytes& frames, uint8_t version, uint8_t flags = 0) {
  Bytes out{'I', 'D', '3', version, 0, flags};
  appendBytes(out, encoded(frames.size(), 4, 7));
  appendBytes(out, frames);
  return out;
}
struct Input {
  Bytes bytes;
  size_t readBytes = 0, maxRead = 0;
  bool failed = false;
};
bool readAt(void* context, uint64_t position, uint8_t* dst, size_t n) {
  auto& r = *static_cast<Input*>(context);
  assert(position <= r.bytes.size() && n <= r.bytes.size() - position);
  r.readBytes += n;
  r.maxRead = std::max(r.maxRead, n);
  if (r.failed) return false;
  std::memcpy(dst, r.bytes.data() + position, n);
  return true;
}
void parseInput(Input& input, Tags& tags) { parse(&input, &readAt, input.bytes.size(), tags); }
Bytes picture(bool front, bool png, size_t size, bool wide = false) {
  Bytes out{static_cast<uint8_t>(wide ? 1 : 0)};
  const char* mime = png ? "image/png" : "image/jpeg";
  out.insert(out.end(), mime, mime + std::strlen(mime) + 1);
  out.push_back(front ? 3 : 0);
  appendBytes(out, wide ? Bytes{0xff, 0xfe, 'x', 0, 0, 0} : Bytes{0});
  appendBytes(out, png ? Bytes{137, 80, 78, 71, 13, 10, 26, 10} : Bytes{0xff, 0xd8, 0xff});
  out.resize(out.size() + size, 0x55);
  return out;
}
}  // namespace

int main() {
  Tags tags;
  Bytes frames;
  frame(frames, "TALB", {3, 'K', 0xc3, 0xb6, 'n', 'y', 'v'}, 4);
  frame(frames, "TPE1", {1, 0xff, 0xfe, 0x50, 0, 0xe9, 0, 0x74, 0, 0x65, 0, 0x72, 0}, 4);
  frame(frames, "TIT2", {2, 0, 'F', 0, 'e', 0, 'j', 0, 0x65, 0, 'z', 0, 'e', 0, 't'}, 4);
  frame(frames, "APIC", picture(false, false, 50), 4);
  frame(frames, "APIC", picture(true, true, 250000, true), 4);
  Input valid{tag(frames, 4)};
  parseInput(valid, tags);
  assert(std::strcmp(tags.album.data(), "Könyv") == 0);
  assert(std::strcmp(tags.artist.data(), "Péter") == 0);
  assert(std::strcmp(tags.title.data(), "Fejezet") == 0);
  assert(tags.picture.front && tags.picture.format == ImageFormat::Png && tags.picture.bytes == 250008);
  assert(valid.bytes[tags.picture.offset] == 137 && valid.maxRead <= 240 && valid.readBytes < 1024);
  std::puts("ID3v2.4 UTF-8/UTF-16, front PNG preference, bounded reads PASS");

  frames.clear();
  appendBytes(frames, {0, 0, 0, 6, 0, 0, 0, 0, 0, 0});  // v2.3 extended header
  frame(frames, "TPE1", {0, 0xc1, 'g', 'n', 'e', 's'}, 3);
  frame(frames, "TIT2", {3, 'A', 0xc0, 0x80}, 3);  // invalid UTF-8
  frame(frames, "TALB", {3, 'x'}, 3, 0x80);            // compressed frame
  frame(frames, "APIC", picture(true, false, 25), 3);
  Input older{tag(frames, 3, 0x40)};
  parseInput(older, tags);
  assert(std::strcmp(tags.artist.data(), "Ágnes") == 0 && std::strcmp(tags.title.data(), "A") == 0);
  assert(!tags.album[0] && tags.picture.format == ImageFormat::Jpeg && tags.picture.bytes == 28);

  frames.clear();
  frame(frames, "TT2", {0, 'O', 'l', 'd'}, 2);
  frame(frames, "PIC", {0, 'J', 'P', 'G', 3, 0, 0xff, 0xd8, 0xff, 0x55}, 2);
  Input legacy{tag(frames, 2)};
  parseInput(legacy, tags);
  assert(std::strcmp(tags.title.data(), "Old") == 0 && tags.picture.bytes == 4);

  Input unsync{tag(frames, 2, 0x80)};
  parseInput(unsync, tags);
  assert(!tags.title[0] && tags.picture.format == ImageFormat::None);
  Input truncated{valid.bytes};
  truncated.bytes.resize(20);
  parseInput(truncated, tags);
  assert(!tags.album[0] && tags.picture.format == ImageFormat::None);
  Input malformed{tag({ 'A', 'P', 'I', 'C', 0x7f, 0xff, 0xff, 0xff, 0, 0 }, 3)};
  parseInput(malformed, tags);
  assert(tags.picture.format == ImageFormat::None);
  frames.clear();
  frame(frames, "APIC", picture(true, false, MAX_PICTURE_BYTES), 3);
  Input big{tag(frames, 3)};
  parseInput(big, tags);
  assert(tags.picture.format == ImageFormat::None && big.readBytes < 1024);
  Input io{valid.bytes};
  io.failed = true;
  parseInput(io, tags);
  assert(!tags.title[0]);
  Input noTags{{0xff, 0xfb, 0x90, 0x44}};
  parseInput(noTags, tags);
  assert(!tags.album[0] && tags.picture.format == ImageFormat::None);
  std::puts("ID3v2.2/v2.3, malformed/oversize/unsupported/read-failure fallback PASS");
}
