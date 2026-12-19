#pragma once
#include "JpegToBmpConverter.h"
class PngToBmpConverter {
 public:
  static bool pngFileTo1BitBmpStreamWithSize(HalFile& source, HalFile& out, int width, int height) {
    ++fake::pngCalls;
    return fake::writeCover(source, out, width, height, 'P');
  }
  static bool pngFileToGray8BmpStreamWithSize(HalFile& source, HalFile& out, int width, int height) {
    ++fake::grayCalls;
    if (fake::failGray) return false;
    return fake::writeCover(source, out, width, height, 'p');
  }
};
