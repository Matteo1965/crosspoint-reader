#if HU_METALIO_MP3 || METALIO_AUDIO_HOST
#include "Mp3Stream.h"

#include <algorithm>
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
  dataStart = 0;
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
    dataStart = tag;
    used = 0;
    eof = false;
    if (!fill()) return false;
  }
  return used > 0;
}

void Mp3Stream::Index::add(Anchor anchor) {
  if (count && anchor.ticks - anchors[count - 1].ticks < uint64_t{strideSeconds} * CLOCK) return;
  if (count == CAPACITY) {
    for (size_t i = 0; i < CAPACITY / 2; ++i) anchors[i] = anchors[i * 2];
    count = CAPACITY / 2;
    strideSeconds *= 2;
    if (anchor.ticks - anchors[count - 1].ticks < uint64_t{strideSeconds} * CLOCK) return;
  }
  anchors[count++] = anchor;
}

Mp3Stream::Anchor Mp3Stream::Index::before(uint64_t ticks) const {
  for (size_t i = count; i > 0; --i) {
    if (anchors[i - 1].ticks <= ticks) return anchors[i - 1];
  }
  return count ? anchors[0] : Anchor{};
}

bool Mp3Stream::resetAt(uint64_t offset) {
  if (offset >= fileBytes || !seek(context, offset)) return false;
  used = skipped = 0;
  eof = decoded = false;
  mp3dec_init(&decoder);
  return fill();
}

bool Mp3Stream::scan(Index* index, Anchor start, uint64_t target, Anchor& found,
                     const std::atomic<bool>& cancelled) {
  if (!resetAt(start.offset)) return false;
  uint64_t offset = start.offset, ticks = start.ticks;
  size_t cursor = 0, junk = 0;
  bool any = false;
  while (!cancelled) {
    if (used - cursor <= OVERLAP_BYTES && !eof) {
      used -= cursor;
      offset += cursor;
      std::memmove(window, window + cursor, used);
      cursor = 0;
      if (!fill()) return false;
    }
    if (cursor >= used) break;
    mp3dec_frame_info_t info{};
    const int count = mp3dec_decode_frame(&decoder, window + cursor, static_cast<int>(used - cursor),
                                         nullptr, &info);
    if (info.frame_bytes < 0 || static_cast<size_t>(info.frame_bytes) > used - cursor) return false;
    size_t consumed = static_cast<size_t>(info.frame_bytes);
    if (count == 0 && info.channels == 0 && !eof && consumed == used - cursor) {
      consumed -= OVERLAP_BYTES;
    }
    if (!consumed) {
      if (eof) break;
      return false;
    }
    if (count > 0 && info.layer == 3 && info.hz >= 8000 && info.hz <= 48000 && CLOCK % info.hz == 0 &&
        info.frame_offset >= 0 && info.frame_offset < info.frame_bytes) {
      Anchor a{ticks, offset + cursor + static_cast<size_t>(info.frame_offset)};
      if (index) index->add(a);
      found = a;
      any = true;
      junk = 0;
      if (!index && ticks + uint64_t{static_cast<unsigned>(count)} * (CLOCK / info.hz) > target) return true;
      ticks += uint64_t{static_cast<unsigned>(count)} * (CLOCK / info.hz);
    } else if ((junk += consumed) > MAX_SKIPPED) {
      return false;
    }
    cursor += consumed;
  }
  if (cancelled || !any) return false;
  if (index) {
    index->ticks = ticks;
    index->bytes = fileBytes;
  }
  return true;
}

bool Mp3Stream::buildIndex(Index& index, const std::atomic<bool>& cancelled) {
  index.count = 0;
  index.ticks = index.bytes = 0;
  index.strideSeconds = 10;
  Anchor ignored;
  return scan(&index, {0, dataStart}, 0, ignored, cancelled);
}

bool Mp3Stream::beginAt(const Index& index, uint32_t seconds, const std::atomic<bool>& cancelled,
                        uint64_t& discardFrames) {
  if (!index.count || index.bytes != fileBytes || !index.ticks) return false;
  const uint64_t target = std::min(uint64_t{seconds} * CLOCK, index.ticks - 1);
  // Start roughly one second before the target so Layer III bit reservoir
  // and resampler history settle before audible output begins.
  const uint64_t warmup = target > CLOCK ? target - CLOCK : 0;
  Anchor at = index.before(warmup);
  if (warmup > at.ticks && !scan(nullptr, at, warmup, at, cancelled)) return false;
  discardFrames = (target - at.ticks) * OUTPUT_RATE / CLOCK;
  return !cancelled && resetAt(at.offset);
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
