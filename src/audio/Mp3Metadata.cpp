#if HU_METALIO_MP3 || METALIO_AUDIO_HOST
#include "Mp3Metadata.h"

#include <algorithm>
#include <cstring>
#include <string_view>

namespace Mp3Metadata {
namespace {
constexpr uint32_t MAX_TAG_BYTES = 16 * 1024 * 1024;
constexpr size_t MAX_FRAMES = 512;
constexpr size_t PREFIX_BYTES = 240;

uint32_t be(const uint8_t* p, size_t count) {
  uint32_t value = 0;
  for (size_t i = 0; i < count; ++i) value = (value << 8) | p[i];
  return value;
}
bool syncsafe(const uint8_t* p, uint32_t& value) {
  value = 0;
  for (size_t i = 0; i < 4; ++i) {
    if (p[i] & 0x80) return false;
    value = (value << 7) | p[i];
  }
  return true;
}

bool append(Text& out, size_t& used, uint32_t cp) {
  if (cp < 32 || (cp >= 0x7f && cp < 0xa0)) cp = ' ';
  if (cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) cp = 0xfffd;
  const size_t count = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
  if (count >= out.size() - used) return false;
  if (count == 1) {
    out[used++] = static_cast<char>(cp);
  } else {
    out[used++] = static_cast<char>((count == 2 ? 0xc0 : count == 3 ? 0xe0 : 0xf0) |
                                    (cp >> (6 * (count - 1))));
    for (size_t i = count - 1; i > 0; --i) out[used++] = static_cast<char>(0x80 | ((cp >> (6 * (i - 1))) & 63));
  }
  out[used] = '\0';
  return true;
}
void textFrame(const uint8_t* p, size_t n, Text& out) {
  if (n < 2 || out[0]) return;
  const uint8_t encoding = *p++;
  --n;
  size_t used = 0, i = 0;
  if (encoding == 0 || encoding == 3) {
    while (i < n && p[i]) {
      uint32_t cp = p[i++];
      if (encoding == 3 && cp >= 0x80) {
        const size_t count = cp >= 0xf0 && cp <= 0xf4 ? 3 :
                             cp >= 0xe0 && cp <= 0xef ? 2 : cp >= 0xc2 && cp <= 0xdf ? 1 : 0;
        if (!count || count > n - i) break;
        cp &= (1u << (6 - count)) - 1;
        bool valid = true;
        for (size_t j = 0; j < count; ++j) {
          const uint8_t b = p[i + j];
          if ((b & 0xc0) != 0x80) { valid = false; break; }
          cp = (cp << 6) | (b & 63);
        }
        if (!valid || cp < (count == 1 ? 0x80u : count == 2 ? 0x800u : 0x10000u) ||
            cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) break;
        i += count;
      }
      if (!append(out, used, cp)) break;
    }
  } else if (encoding == 1 || encoding == 2) {
    bool little = false;
    if (encoding == 1) {
      if (n < 2) return;
      if (p[0] == 0xff && p[1] == 0xfe) little = true;
      else if (p[0] != 0xfe || p[1] != 0xff) return;
      i = 2;
    }
    const auto unit = [&](size_t at) -> uint32_t {
      return little ? (static_cast<uint32_t>(p[at + 1]) << 8) | p[at] : be(p + at, 2);
    };
    while (i + 1 < n) {
      uint32_t cp = unit(i);
      i += 2;
      if (!cp) break;
      if (cp >= 0xd800 && cp <= 0xdbff) {
        if (i + 1 >= n) break;
        const uint32_t low = unit(i);
        if (low >= 0xdc00 && low <= 0xdfff) {
          cp = 0x10000 + ((cp - 0xd800) << 10) + low - 0xdc00;
          i += 2;
        }
      }
      if (!append(out, used, cp)) break;
    }
  }
  // Whitespace-only tags should not suppress the filename fallback.
  while (used && out[used - 1] == ' ') out[--used] = '\0';
}
void pictureFrame(const uint8_t* p, size_t n, uint64_t offset, uint32_t length, bool v22, Picture& picture) {
  if (n < 6 || p[0] > 3) return;
  const uint8_t encoding = p[0];
  size_t i = 1;
  if (v22) {
    i += 3;  // PIC has a three-byte image format, no MIME terminator.
  } else {
    while (i < n && p[i]) ++i;
    if (i == n) return;
    ++i;
  }
  if (i >= n) return;
  const bool front = p[i++] == 3;
  if (picture.format != ImageFormat::None && (picture.front || !front)) return;
  bool terminated = false;
  if (encoding == 1 || encoding == 2) {
    while (i + 1 < n) {
      if (!p[i] && !p[i + 1]) { i += 2; terminated = true; break; }
      i += 2;
    }
  } else {
    while (i < n) {
      if (p[i++] == 0) { terminated = true; break; }
    }
  }
  if (!terminated || i >= n || i >= length || length - i > MAX_PICTURE_BYTES) return;
  const auto format = imageFormat(p + i, n - i);
  if (format != ImageFormat::None) picture = {offset + i, static_cast<uint32_t>(length - i), format, front};
}
}  // namespace

ImageFormat imageFormat(const uint8_t* data, size_t size) {
  static constexpr uint8_t png[] = {137, 80, 78, 71, 13, 10, 26, 10};
  if (size >= sizeof(png) && std::memcmp(data, png, sizeof(png)) == 0) return ImageFormat::Png;
  if (size >= 3 && data[0] == 0xff && data[1] == 0xd8 && data[2] == 0xff) return ImageFormat::Jpeg;
  return ImageFormat::None;
}

void parse(void* context, ReadAt read, uint64_t size, Tags& tags) {
  tags.album.fill(0);
  tags.title.fill(0);
  tags.artist.fill(0);
  tags.picture = {};
  uint8_t header[10]{};
  if (!read || size < sizeof(header) || !read(context, 0, header, sizeof(header)) ||
      std::memcmp(header, "ID3", 3)) return;
  const uint8_t version = header[3];
  const uint8_t flags = header[5];
  uint32_t tagSize = 0;
  // Global unsynchronisation and v2.2 compression cannot be interpreted as
  // raw SD extents. Fall back to the filename and sidecar, not invalid bytes.
  if (version < 2 || version > 4 || (flags & 0x80) || (version == 2 && (flags & 0x40)) ||
      !syncsafe(header + 6, tagSize) || tagSize > MAX_TAG_BYTES || tagSize > size - 10) return;
  const uint64_t end = 10 + tagSize;
  uint64_t pos = 10;
  if (version >= 3 && (flags & 0x40)) {
    uint8_t ext[4];
    uint32_t extSize = 0;
    if (end - pos < 4 || !read(context, pos, ext, sizeof(ext))) return;
    if (version == 3) {
      const auto bytes = be(ext, 4);
      if (bytes < 6 || bytes > end - pos - 4) return;
      extSize = bytes + 4;
    } else if (!syncsafe(ext, extSize) || extSize < 6) return;
    if (extSize > end - pos) return;
    pos += extSize;
  }
  const size_t headerSize = version == 2 ? 6 : 10;
  const size_t idSize = version == 2 ? 3 : 4;
  uint8_t prefix[PREFIX_BYTES];
  for (size_t frames = 0; frames < MAX_FRAMES && end - pos >= headerSize; ++frames) {
    if (!read(context, pos, header, headerSize) || !header[0]) break;
    bool valid = true;
    for (size_t i = 0; i < idSize; ++i) {
      if (!((header[i] >= 'A' && header[i] <= 'Z') || (header[i] >= '0' && header[i] <= '9'))) valid = false;
    }
    if (!valid) break;
    const std::string_view id(reinterpret_cast<const char*>(header), idSize);
    uint32_t length = 0;
    if (version == 4) {
      if (!syncsafe(header + 4, length)) break;
    } else {
      length = be(header + idSize, version == 2 ? 3 : 4);
    }
    pos += headerSize;
    if (length > end - pos) break;
    const uint64_t payload = pos;
    pos += length;
    // Do not interpret grouped, compressed, encrypted, or unsynchronised
    // frames as plain metadata. Status flags (header[8]) are harmless.
    if (!length || (version >= 3 && header[9] != 0)) continue;
    Text* target = nullptr;
    if (id == "TALB" || id == "TAL") target = &tags.album;
    else if (id == "TIT2" || id == "TT2") target = &tags.title;
    else if (id == "TPE1" || id == "TP1") target = &tags.artist;
    const bool isPicture = id == "APIC" || id == "PIC";
    if (!target && !isPicture) continue;
    const size_t n = std::min<size_t>(length, sizeof(prefix));
    if (!read(context, payload, prefix, n)) break;
    if (target) textFrame(prefix, n, *target);
    else pictureFrame(prefix, n, payload, length, version == 2, tags.picture);
  }
}
}  // namespace Mp3Metadata
#endif
