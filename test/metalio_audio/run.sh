#!/usr/bin/env bash
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

for rate in 8000 16000 22050; do
  ffmpeg -hide_banner -loglevel error -f lavfi -i "sine=frequency=440:sample_rate=$rate:duration=2" \
    -ac 1 -c:a libmp3lame -b:a 32k -id3v2_version 0 -write_id3v1 0 "$tmp/$rate.mp3"
done
for rate in 24000 44100 48000; do
  ffmpeg -hide_banner -loglevel error -f lavfi -i "sine=frequency=440:sample_rate=$rate:duration=2" \
    -f lavfi -i "sine=frequency=880:sample_rate=$rate:duration=2" -filter_complex amerge=inputs=2 \
    -ac 2 -c:a libmp3lame -q:a 4 -id3v2_version 0 -write_id3v1 0 "$tmp/$rate.mp3"
done
g++ -std=c++20 -O2 -Wall -Wextra -Werror -DMETALIO_AUDIO_HOST=1 -Isrc/audio \
  src/audio/Mp3Stream.cpp src/audio/Resampler.cpp test/metalio_audio/Mp3StreamTest.cpp -o "$tmp/mp3-test"
"$tmp/mp3-test" "$tmp/8000.mp3" "$tmp/16000.mp3" "$tmp/22050.mp3" \
  "$tmp/24000.mp3" "$tmp/44100.mp3" "$tmp/48000.mp3"
g++ -std=c++20 -O2 -Wall -Wextra -Werror -pthread -DHU_METALIO_MP3=1 -Isrc/audio -Itest/metalio_audio/stubs \
  src/audio/Mp3Stream.cpp src/audio/Resampler.cpp src/audio/MetalioMp3Player.cpp \
  test/metalio_audio/PlayerLifecycleTest.cpp -o "$tmp/lifecycle-test"
"$tmp/lifecycle-test" "$tmp/44100.mp3"
