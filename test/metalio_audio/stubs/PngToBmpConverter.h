#pragma once
#include "JpegToBmpConverter.h"
class PngToBmpConverter {
 public:
  static bool pngFileTo1BitBmpStreamWithSize(HalFile& source, HalFile& out, int width, int height) {
    ++fake::pngCalls;
    return fake::writeCover(source, out, width, height, 'P');
  }
};
