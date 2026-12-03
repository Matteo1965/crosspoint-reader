#include "ProgressiveJpeg.h"
#include <HalMemory.h>
#include <Logging.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <algorithm>
#include <cstdlib>

#if defined(BOARD_HAS_PSRAM)
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_SIMD
#define STBI_MAX_DIMENSIONS 4096
#define STBI_MALLOC(n) heap_caps_malloc((n), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define STBI_REALLOC(p,n) heap_caps_realloc((p),(n), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define STBI_FREE(p) heap_caps_free(p)
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "vendor/stb_image.h"
namespace {
struct Input { HalFile* file; unsigned reads = 0; bool failed = false; };
int readInput(void* user, char* data, int size) {
  auto& in = *static_cast<Input*>(user);
  if (++in.reads % 16 == 0) vTaskDelay(1);
  int n = in.file->read(reinterpret_cast<uint8_t*>(data), size);
  if (n < 0) { in.failed = true; return 0; }
  return n;
}
void skipInput(void* user, int n) {
  auto& in = *static_cast<Input*>(user);
  const int64_t target = static_cast<int64_t>(in.file->position()) + n;
  if (target < 0 || target > static_cast<int64_t>(in.file->size()) ||
      !in.file->seek(static_cast<uint32_t>(target))) in.failed = true;
}
int eofInput(void* user) {
  auto& in = *static_cast<Input*>(user);
  return in.failed || in.file->position() >= in.file->size();
}
}
#endif

void ProgressiveJpeg::Deleter::operator()(uint8_t* p) const { heap_caps_free(p); }
ProgressiveJpeg::Pixels ProgressiveJpeg::decode(HalFile& file, int width, int height) {
#if defined(BOARD_HAS_PSRAM)
  if (width <= 0 || height <= 0 || width > 4096 || height > 4096) return {};
  // Worst case 4:4:4/CMYK: padded coefficients + component buffers.
  const size_t padded = static_cast<size_t>((width + 31) & ~31) * ((height + 31) & ~31);
  const auto heap = HalMemory::getPsramHeap();
  if (padded > 1500000 || padded * 15 + 128 * 1024 > heap.freeBytes ||
      padded * 3 > heap.largestBlockBytes || !file.seek(0)) {
    LOG_INF("PJPG", "Full decode skipped %dx%d (PSRAM free=%u largest=%u)", width, height, static_cast<unsigned>(heap.freeBytes), static_cast<unsigned>(heap.largestBlockBytes));
    return {};
  }
  Input in{&file};
  stbi_io_callbacks callbacks{readInput, skipInput, eofInput};
  int w = 0, h = 0, components = 0;
  // Decode RGB explicitly and convert in place. This also handles JPEGs
  // whose grayscale shortcut would use only the luminance component.
  Pixels pixels(stbi_load_from_callbacks(&callbacks, &in, &w, &h, &components, 3));
  if (pixels && !in.failed && w == width && h == height) {
    const size_t count = static_cast<size_t>(w) * h;
    for (size_t i = 0; i < count; ++i) {
      const size_t j = i * 3;
      pixels[i] = static_cast<uint8_t>((77u * pixels[j] + 150u * pixels[j + 1] + 29u * pixels[j + 2] + 128u) >> 8);
      if ((i & 65535u) == 65535u) vTaskDelay(1);
    }
  }
  if (!pixels || in.failed || w != width || h != height) {
    LOG_ERR("PJPG", "Full decode failed: %s", stbi_failure_reason());
    return {};
  }
  LOG_INF("PJPG", "Full progressive JPEG decoded %dx%d, components=%d", w, h, components);
  return pixels;
#else
  (void)file; (void)width; (void)height;
  return {};
#endif
}
