#include "Mp3Stream.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

namespace {
struct Input {
  std::vector<uint8_t> data;
  size_t position = 0;
  bool failReads = false;
  unsigned seeks = 0;
};

int read(void* ctx, uint8_t* dst, size_t count) {
  auto& input = *static_cast<Input*>(ctx);
  if (input.failReads) return -1;
  count = std::min({count, input.data.size() - input.position, size_t{431}});
  std::memcpy(dst, input.data.data() + input.position, count);
  input.position += count;
  return static_cast<int>(count);
}

bool seek(void* ctx, uint64_t position) {
  auto& input = *static_cast<Input*>(ctx);
  if (position > input.data.size()) return false;
  input.position = static_cast<size_t>(position);
  ++input.seeks;
  return true;
}

Input fromFile(const char* fileName) {
  std::ifstream file(fileName, std::ios::binary);
  assert(file);
  return {{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()}};
}

void checkAudio(Input input, bool mono, bool tagged) {
  auto stream = std::make_unique<Mp3Stream>();
  assert(stream->begin(&input, read, seek, input.data.size()));
  assert(!tagged || input.seeks == 1);
  size_t frames = 0;
  int64_t energy = 0;
  int64_t difference = 0;
  bool ended = false;
  for (size_t attempts = 0; attempts < 10000; ++attempts) {
    const auto block = stream->next();
    assert(block.result != Mp3Stream::Result::Error);
    if (block.result == Mp3Stream::Result::End) {
      ended = true;
      break;
    }
    if (block.result != Mp3Stream::Result::Frames) continue;
    frames += block.frames;
    for (size_t i = 0; i < block.frames; ++i) {
      energy += std::abs(static_cast<int>(block.stereo[2 * i]));
      difference += std::abs(static_cast<int>(block.stereo[2 * i]) - block.stereo[2 * i + 1]);
    }
  }
  // Encoder delay/padding is allowed; the decoder intentionally plays all frames.
  assert(ended && frames >= 31000 && frames <= 36000);
  assert(energy > static_cast<int64_t>(frames) * 100);
  assert(mono ? difference == 0 : difference > static_cast<int64_t>(frames) * 100);
  std::printf("MP3 decoded: %zu stereo frames, mean |left| = %lld\n", frames,
              static_cast<long long>(energy / frames));
}
}  // namespace

int main(int argc, char** argv) {
  assert(argc == 7);
  for (int i = 1; i < argc; ++i) checkAudio(fromFile(argv[i]), i <= 3, false);

  auto original = fromFile(argv[1]);
  // 200 KiB ID3 tag without decoding or copying the tag into frame storage.
  const size_t tagSize = 200 * 1024;
  Input tagged;
  tagged.data.resize(tagSize + 10);
  std::memcpy(tagged.data.data(), "ID3", 3);
  tagged.data[3] = 3;
  for (int i = 0; i < 4; ++i) tagged.data[9 - i] = (tagSize >> (7 * i)) & 127;
  tagged.data.insert(tagged.data.end(), original.data.begin(), original.data.end());
  checkAudio(std::move(tagged), true, true);

  Input junk;
  junk.data.assign(16380, 0x55);  // first frame crosses the refill boundary
  junk.data.insert(junk.data.end(), original.data.begin(), original.data.end());
  checkAudio(std::move(junk), true, false);
  auto stream = std::make_unique<Mp3Stream>();
  Input corrupt;
  corrupt.data.assign(300 * 1024, 0x55);
  assert(stream->begin(&corrupt, read, seek, corrupt.data.size()));
  bool failed = false;
  for (size_t i = 0; i < 100; ++i) {
    if (stream->next().result == Mp3Stream::Result::Error) {
      failed = true;
      break;
    }
  }
  assert(failed);
  Input broken = original;
  broken.failReads = true;
  assert(!stream->begin(&broken, read, seek, broken.data.size()));
  Input empty;
  assert(!stream->begin(&empty, read, seek, 0));
  std::printf("Tag, boundary, corruption and read error checks PASS; decoder object %zu bytes\n", sizeof(Mp3Stream));
}
