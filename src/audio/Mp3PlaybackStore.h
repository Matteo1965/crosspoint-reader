#pragma once

#if HU_METALIO_MP3
#include <cstdint>
#include <string>

namespace Mp3PlaybackStore {
// SD-only state, separate from EPUB metadata. A missing or unreadable file
// never prevents playback. Position belongs to the exact path/size/mtime.
struct LastTrack {
  std::string path;
  bool active = false;
  bool bluetooth = false;
};
LastTrack loadLastTrack();
bool saveLastTrack(const std::string& path, bool active, bool bluetooth);
uint32_t loadPosition(const std::string& path);
bool savePosition(const std::string& path, uint32_t seconds);
uint8_t loadVolume();
bool saveVolume(uint8_t level);
// Adjacent MP3s in the same directory in the browser's natural filename order.
std::string nextTrack(const std::string& path);
std::string previousTrack(const std::string& path);
}
#endif
