#pragma once
#include <HalStorage.h>
#include <cassert>
namespace fake {
inline bool failJpeg = false, failGray = false;
inline unsigned jpegCalls = 0, pngCalls = 0, grayCalls = 0;
inline bool writeCover(HalFile& source, HalFile& out, int width, int height, char type) {
  unsigned char sig[3];
  assert(source.read(sig, sizeof(sig)) == sizeof(sig));
  assert((width == 466 && height == 700) || (width == 160 && height == 240));
  assert((type == 'J' || type == 'j') ? (sig[0] == 0xff && sig[1] == 0xd8) : sig[0] == 137);
  return out.write(&type, 1) == 1;
}
}
class JpegToBmpConverter {
 public:
  static bool jpegFileTo1BitBmpStreamWithSize(HalFile& source, HalFile& out, int width, int height) {
    ++fake::jpegCalls;
    const bool ok = fake::writeCover(source, out, width, height, 'J');
    return ok && !fake::failJpeg;
  }
  static bool jpegFileToGray8BmpStreamWithSize(HalFile& source, HalFile& out, int width, int height) {
    ++fake::grayCalls;
    if (fake::failGray) return false;
    return fake::writeCover(source, out, width, height, 'j');
  }
};
