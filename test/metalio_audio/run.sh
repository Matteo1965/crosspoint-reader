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
ffmpeg -hide_banner -loglevel error -f lavfi -i "sine=frequency=340:sample_rate=44100:duration=30" \
  -f lavfi -i "anoisesrc=color=pink:sample_rate=44100:duration=45" -filter_complex "[0:a][1:a]concat=n=2:v=0:a=1" \
  -c:a libmp3lame -q:a 5 "$tmp/long-vbr.mp3"
g++ -std=c++20 -O2 -Wall -Wextra -Werror -DMETALIO_AUDIO_HOST=1 -Isrc/audio \
  src/audio/Mp3Stream.cpp src/audio/Resampler.cpp test/metalio_audio/Mp3StreamTest.cpp -o "$tmp/mp3-test"
"$tmp/mp3-test" "$tmp/8000.mp3" "$tmp/16000.mp3" "$tmp/22050.mp3" \
  "$tmp/24000.mp3" "$tmp/44100.mp3" "$tmp/48000.mp3" "$tmp/long-vbr.mp3"
g++ -std=c++20 -O2 -Wall -Wextra -Werror -pthread -DHU_METALIO_MP3=1 -Isrc/audio -Itest/metalio_audio/stubs \
  src/audio/Mp3Stream.cpp src/audio/Resampler.cpp src/audio/MetalioMp3Player.cpp \
  test/metalio_audio/PlayerLifecycleTest.cpp -o "$tmp/lifecycle-test"
"$tmp/lifecycle-test" "$tmp/44100.mp3" "$tmp/long-vbr.mp3"

# Use the repository comparator itself, not a second implementation.
# The connector-only local checkout may supply the same source separately.
fs_source=${FS_HELPERS_SOURCE:-lib/FsHelpers/FsHelpers.cpp}
python3 - "$fs_source" "$tmp/FsHelpersForTest.cpp" <<'PY'
from pathlib import Path
import sys
s = Path(sys.argv[1]).read_text()
chunks = []
for name in ("naturalLess", "checkFileExtension"):
    start = s.index("bool " + name + "(")
    end = s.index("\n}", start) + 2
    chunks.append(s[start:end])
Path(sys.argv[2]).write_text('#include "FsHelpers.h"\n#include <cctype>\n#include <cstring>\nnamespace FsHelpers {\n' + '\n'.join(chunks) + '\n}\n')
PY
mkdir -p "$tmp/sd"
g++ -std=c++20 -O2 -Wall -Wextra -Werror -DHU_METALIO_MP3=1 -Isrc/audio -Itest/metalio_audio/stubs \
  src/audio/Mp3PlaybackStore.cpp "$tmp/FsHelpersForTest.cpp" test/metalio_audio/PlaybackStoreTest.cpp -o "$tmp/store-test"
"$tmp/store-test" "$tmp/sd"

g++ -std=c++20 -O2 -Wall -Wextra -Werror -DMETALIO_AUDIO_HOST=1 -Isrc/audio \
  src/audio/Mp3Metadata.cpp test/metalio_audio/Mp3MetadataTest.cpp -o "$tmp/metadata-test"
"$tmp/metadata-test"

g++ -std=c++20 -O2 -Wall -Wextra -Werror -pthread -DHU_METALIO_MP3=1 -DMAX_WIDTH=3072 -Isrc/audio -Itest/metalio_audio/stubs \
  src/audio/Mp3Metadata.cpp src/audio/Mp3Artwork.cpp test/metalio_audio/Mp3ArtworkTest.cpp -o "$tmp/artwork-test"
"$tmp/artwork-test" "$tmp/sd"

g++ -std=c++20 -O2 -Wall -Wextra -Werror -DHU_METALIO_MP3=1 -Ilib/hal -Itest/metalio_audio/stubs \
  lib/hal/HalMetalioBluetooth.cpp lib/hal/HalMetalioSpeaker.cpp test/metalio_audio/BluetoothHalTest.cpp -o "$tmp/bt-hal-test"
"$tmp/bt-hal-test"

python3 test/metalio_audio/generate_bluetooth_icons.py --check
sdk_ui=${FREEINK_UI_INCLUDE:-freeink-sdk/libs/ui/FreeInkUI/include}
g++ -std=c++20 -O2 -Wall -Wextra -Werror -isystem "$sdk_ui" -Isrc/activities/util -Isrc \
  "$sdk_ui/../src/FreeInkUI.cpp" test/metalio_audio/Mp3PlayerLayoutTest.cpp -o "$tmp/layout-test"
"$tmp/layout-test"
