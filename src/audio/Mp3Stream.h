#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "Resampler.h"
#include "vendor/minimp3.h"

// One bounded decoder, stored in PSRAM by its firmware owner. The callbacks
// are synchronous and belong to the decoder task; no file API leaks in here.
class Mp3Stream {
 public:
  static constexpr uint32_t OUTPUT_RATE = 16000;
  enum class Result { Frames, More, End, Error };
  struct Block {
    Result result;
    const int16_t* stereo = nullptr;
    size_t frames = 0;
  };
  using Read = int (*)(void*, uint8_t*, size_t);
  using Seek = bool (*)(void*, uint64_t);

  bool begin(void* context, Read read, Seek seek, uint64_t fileBytes);
  Block next();

  // Header-only scan; no PCM decode or unbounded allocation. MP3 sample
  // rates divide this clock exactly, including MPEG 2.5.
  static constexpr uint32_t CLOCK = 14112000;
  struct Anchor { uint64_t ticks = 0, offset = 0; };
  struct Index {
    static constexpr size_t CAPACITY = 128;
    Anchor anchors[CAPACITY]{};
    size_t count = 0;
    uint64_t ticks = 0;
    uint64_t bytes = 0;
    uint32_t strideSeconds = 10;
    void add(Anchor anchor);
    Anchor before(uint64_t ticks) const;
  };
  bool buildIndex(Index& index, const std::atomic<bool>& cancelled);
  bool beginAt(const Index& index, uint32_t seconds, const std::atomic<bool>& cancelled,
               uint64_t& discardFrames);
 private:
  bool resetAt(uint64_t offset);
  bool scan(Index* index, Anchor start, uint64_t target, Anchor& found,
            const std::atomic<bool>& cancelled);

  static constexpr size_t WINDOW_BYTES = 16384;
  static constexpr size_t OVERLAP_BYTES = 8192;
  static constexpr size_t MAX_SKIPPED = 256 * 1024;
  static constexpr size_t MAX_OUTPUT_FRAMES = 2350;
  bool fill();

  void* context = nullptr;
  Read read = nullptr;
  Seek seek = nullptr;
  uint64_t fileBytes = 0;
  uint64_t dataStart = 0;
  size_t used = 0;
  size_t skipped = 0;
  bool eof = false;
  bool decoded = false;
  mp3dec_t decoder{};
  Resampler resampler;
  uint8_t window[WINDOW_BYTES];
  int16_t samples[MINIMP3_MAX_SAMPLES_PER_FRAME];
  int16_t output[MAX_OUTPUT_FRAMES * 2];
};
