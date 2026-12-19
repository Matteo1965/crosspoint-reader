#pragma once
#include <cstddef>
#include <cstdint>
#include "Mp3Metadata.h"
struct ImageDimensions { int16_t width, height; };
class ImageDimsProbe {
 public:
  // The host artwork test substitutes the platform image decoder/probe;
  // real JPEG/PNG decoding is exercised by target build/device tests.
  size_t write(const uint8_t* bytes, size_t count) {
    valid = Mp3Metadata::imageFormat(bytes, count) != Mp3Metadata::ImageFormat::None;
    return valid ? 0 : count;
  }
  bool getDimensions(ImageDimensions& dims) const {
    dims = {600, 900};
    return valid;
  }
 private:
  bool valid = false;
};
