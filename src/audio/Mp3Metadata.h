#pragma once

#if HU_METALIO_MP3 || METALIO_AUDIO_HOST
#include <array>
#include <cstddef>
#include <cstdint>

namespace Mp3Metadata {
using Text = std::array<char, 193>;
enum class ImageFormat : uint8_t { None, Jpeg, Png };
struct Picture {
  uint64_t offset = 0;
  uint32_t bytes = 0;
  ImageFormat format = ImageFormat::None;
  bool front = false;
};
struct Tags {
  Text album{}, title{}, artist{};
  Picture picture{};
};
// Random reads are bounded by the supplied file size. Only a small metadata
// prefix is read; compressed artwork is represented by its on-disk extent.
using ReadAt = bool (*)(void*, uint64_t, uint8_t*, size_t);
constexpr uint32_t MAX_PICTURE_BYTES = 2 * 1024 * 1024;
void parse(void* context, ReadAt read, uint64_t size, Tags& tags);
ImageFormat imageFormat(const uint8_t* data, size_t size);
}  // namespace Mp3Metadata
#endif
