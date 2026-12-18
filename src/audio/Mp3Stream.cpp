#if HU_METALIO_MP3 || METALIO_AUDIO_HOST
#include "Mp3Stream.h"

#include <cstring>

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "vendor/minimp3.h"

bool Mp3Stream::fill() {
  while (!eof && used < WINDOW_BYTES) {
    const size_t requested = WINDOW_BYTES - used;
    const int n = read(context, window + used, requested);
    if (n < 0 || static_cast<size_t>(n) > requested) return false;
    if (n == 0) {
      eof = true;
      break;
    }
    used += static_cast<size_t>(n);
  }
  return true;
}

bool Mp3Stream::begin(void* newContext, Read newRead, Seek newSeek, uint64_t bytes) {
  context = newContext;
  read = newRead;
  seek = newSeek;
  fileBytes = bytes;
  used = skipped = 0;
  eof = decoded = false;
  mp3dec_init(&decoder);
  if (!read || !seek || fileBytes < 4 || !fill()) return false;
  // Skip ID3v2 (often megabytes of cover art) directly on SD.
  if (used >= 10 && std::memcmp(window, "ID3", 3) == 0) {
    if ((window[6] | window[7] | window[8] | window[9]) & 0x80) return false;
    uint64_t tag = (static_cast<uint32_t>(window[6]) << 21) |
                   (static_cast<uint32_t>(window[7]) << 14) |
                   (static_cast<uint32_t>(window[8]) << 7) | window[9];
    tag += 10;
    if (window[3] == 4 && (window[5] & 0x10)) tag += 10;
    if (tag >= fileBytes || !seek(context, tag)) return false;
    used = 0;
    eof = false;
    if (!fill()) return false;
  }
  return used > 0;
}

Mp3Stream::Block Mp3Stream::next() {
  if (!fill()) return {Result::Error};
  if (used == 0) return {decoded ? Result::End : Result::Error};
  mp3dec_frame_info_t info{};
  const int count = mp3dec_decode_frame(&decoder, window, static_cast<int>(used), samples, &info);
  if (info.frame_bytes < 0 || static_cast<size_t>(info.frame_bytes) > used) return {Result::Error};
  size_t consumed = static_cast<size_t>(info.frame_bytes);
  // A resync at the end of the read window can need several more MP3
  // frames. Retain the overlap when the library finds no frame at all.
  if (count == 0 && info.channels == 0 && !eof && consumed == used) {
    consumed = used - OVERLAP_BYTES;
  }
  if (consumed == 0) {
    if (eof) {
      used = 0;
      return {decoded ? Result::End : Result::Error};
    }
    return {Result::Error};
  }
  used -= consumed;
  std::memmove(window, window + consumed, used);
  if (count <= 0) {
    skipped += consumed;
    return {skipped > MAX_SKIPPED ? Result::Error : Result::More};
  }
  if (count > 1152 || info.layer != 3 || (info.channels != 1 && info.channels != 2) ||
      info.hz < 8000 || info.hz > 48000) return {Result::Error};
  if (info.channels == 1) {
    for (size_t i = static_cast<size_t>(count); i-- > 0;) {
      samples[2 * i] = samples[i];
      samples[2 * i + 1] = samples[i];
    }
  }
  const uint32_t rate = static_cast<uint32_t>(info.hz);
  if (!decoded || resampler.inRate() != rate) {
    if (!resampler.configure(rate, OUTPUT_RATE)) return {Result::Error};
  }
  if (resampler.maxOutput(static_cast<size_t>(count)) > MAX_OUTPUT_FRAMES) return {Result::Error};
  const size_t frames = resampler.process(samples, static_cast<size_t>(count), output);
  decoded = true;
  skipped = 0;
  return {frames > 0 ? Result::Frames : Result::More, output, frames};
}
#endif
