#pragma once
#include <HalStorage.h>
#include <cassert>
namespace fake {
inline bool failJpeg = false;
inline unsigned jpegCalls = 0, pngCalls = 0;
inline bool writeCover(HalFile& source, HalFile& out, int width, int height, char type) {
  unsigned char sig[3];
  assert(source.read(sig, sizeof(sig)) == sizeof(sig));
  assert(width == 240 && height == 360);
  assert(type == 'J' ? (sig[0] == 0xff && sig[1] == 0xd8) : sig[0] == 137);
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
};
