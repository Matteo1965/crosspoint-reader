#pragma once

#if HU_METALIO_MP3
#include <string>

#include "Mp3Metadata.h"

// One temporary, screen-owned thumbnail. All mutations occur on the activity
// task with rendering excluded; the render task only reads the finished BMP.
class Mp3Artwork {
 public:
  static constexpr const char* CACHE_PATH = "/.crosspoint/audio/.mp3-player-cover.bmp";
  explicit Mp3Artwork(const char* outputPath = CACHE_PATH, int maxWidth = 552, int maxHeight = 700)
      : outputPath(outputPath), maxWidth(maxWidth), maxHeight(maxHeight) {}
  void load(const std::string& path);
  const char* cachePath() const { return outputPath; }
  void clear();
  bool hasCover() const { return ready; }
  const Mp3Metadata::Tags& tags() const { return metadata; }

 private:
  const char* outputPath;
  int maxWidth, maxHeight;
  Mp3Metadata::Tags metadata;
  bool ready = false;
};
#endif
