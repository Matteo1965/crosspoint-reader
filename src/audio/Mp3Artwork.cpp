#if HU_METALIO_MP3
#include "Mp3Artwork.h"

#include <Epub/converters/ImageDimsProbe.h>
#include <HalMemory.h>
#include <HalStorage.h>
#include <JpegToBmpConverter.h>
#include <PngToBmpConverter.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>

namespace {
constexpr char SOURCE_PATH[] = "/.crosspoint/audio/.mp3-player-cover-source.tmp";
constexpr size_t CHUNK = 4096;
constexpr size_t MAX_PROBE = 128 * 1024;
constexpr int ARTWORK_MAX_WIDTH = 512;
constexpr int ARTWORK_MAX_HEIGHT = 660;
using Mp3Metadata::ImageFormat;

void removeIfPresent(const char* path) {
  if (Storage.exists(path)) Storage.remove(path);
}
bool readAt(void* context, uint64_t position, uint8_t* data, size_t count) {
  auto& file = *static_cast<HalFile*>(context);
  return file.seek64(position) && file.read(data, count) == static_cast<int>(count);
}

bool extract(HalFile& source, const Mp3Metadata::Picture& picture, uint8_t* buffer) {
  HalFile out;
  if (!Storage.openFileForWrite("MP3", SOURCE_PATH, out)) return false;
  bool ok = source.seek64(picture.offset);
  uint32_t remaining = picture.bytes;
  while (ok && remaining) {
    const size_t n = std::min<size_t>(remaining, CHUNK);
    ok = source.read(buffer, n) == static_cast<int>(n) && out.write(buffer, n) == n;
    remaining -= n;
    vTaskDelay(1);
  }
  return out.close() && ok;
}

// Keep the original aspect ratio while using the existing thumbnail converters
// (their default is fill rather than fit). Probe before decoder allocations.
bool convertCover(const std::string& path, uint8_t* buffer) {
  HalFile image;
  if (!Storage.openFileForRead("MP3", path, image) || image.isDirectory()) return false;
  const uint64_t bytes = image.fileSize64();
  if (bytes < 8 || bytes > Mp3Metadata::MAX_PICTURE_BYTES ||
      image.read(buffer, 8) != 8 || !image.seek64(0)) return false;
  const auto format = Mp3Metadata::imageFormat(buffer, 8);
  if (format == ImageFormat::None) return false;
  ImageDimsProbe probe;
  ImageDimensions dims{};
  for (size_t consumed = 0; consumed < MAX_PROBE;) {
    const int n = image.read(buffer, std::min(CHUNK, MAX_PROBE - consumed));
    if (n <= 0) break;
    consumed += static_cast<size_t>(n);
    if (probe.write(buffer, n) != static_cast<size_t>(n)) break;
    vTaskDelay(1);
  }
  if (!probe.getDimensions(dims) || dims.width <= 0 || dims.height <= 0 ||
      dims.width > 2048 || dims.height > 3072 ||
      int32_t{dims.width} * dims.height > 4 * 1024 * 1024 ||
      dims.width > 10 * dims.height || dims.height > 10 * dims.width || !image.seek64(0)) return false;
  int width = ARTWORK_MAX_WIDTH, height = ARTWORK_MAX_HEIGHT;
  if (int32_t{dims.width} * ARTWORK_MAX_HEIGHT >= int32_t{dims.height} * ARTWORK_MAX_WIDTH) {
    height = std::max(1, ARTWORK_MAX_WIDTH * dims.height / dims.width);
  } else {
    width = std::max(1, ARTWORK_MAX_HEIGHT * dims.width / dims.height);
  }
  HalFile bmp;
  if (!Storage.openFileForWrite("MP3", Mp3Artwork::CACHE_PATH, bmp)) return false;
  const bool converted = format == ImageFormat::Jpeg
      ? JpegToBmpConverter::jpegFileTo1BitBmpStreamWithSize(image, bmp, width, height)
      : PngToBmpConverter::pngFileTo1BitBmpStreamWithSize(image, bmp, width, height);
  // Keep the 1-bit preview as fallback and append its native grayscale twin,
  // the same on-disk format used by the EPUB cover renderer.
  if (converted && image.seek64(0)) {
    if (format == ImageFormat::Jpeg) {
      JpegToBmpConverter::jpegFileToGray8BmpStreamWithSize(image, bmp, width, height);
    } else {
      PngToBmpConverter::pngFileToGray8BmpStreamWithSize(image, bmp, width, height);
    }
  }
  const bool closed = bmp.close();
  if (converted && closed) return true;
  removeIfPresent(Mp3Artwork::CACHE_PATH);
  return false;
}
}  // namespace

void Mp3Artwork::clear() {
  ready = false;
  removeIfPresent(CACHE_PATH);
  removeIfPresent(SOURCE_PATH);
}

void Mp3Artwork::load(const std::string& path) {
  clear();
  metadata.album.fill(0);
  metadata.title.fill(0);
  metadata.artist.fill(0);
  metadata.picture = {};
  HalFile mp3;
  if (!Storage.openFileForRead("MP3", path, mp3)) return;
  Mp3Metadata::parse(&mp3, &readAt, mp3.fileSize64(), metadata);
  if (!Storage.ensureDirectoryExists("/.crosspoint") || !Storage.ensureDirectoryExists("/.crosspoint/audio")) return;
  auto scratch = HalMemory::allocatePsram(CHUNK);
  if (!scratch) return;
  if (metadata.picture.format != ImageFormat::None) {
    const bool extracted = extract(mp3, metadata.picture, scratch.get());
    mp3.close();
    if (extracted) ready = convertCover(SOURCE_PATH, scratch.get());
    removeIfPresent(SOURCE_PATH);
    if (ready) return;
  } else {
    mp3.close();
  }
  const size_t slash = path.find_last_of('/');
  const std::string folder = slash == std::string::npos ? "/" : path.substr(0, slash + 1);
  for (const char* name : {"cover.jpg", "cover.jpeg", "cover.png"}) {
    const std::string candidate = folder + name;
    if (Storage.exists(candidate.c_str()) && convertCover(candidate, scratch.get())) {
      ready = true;
      return;
    }
  }
}
#endif
