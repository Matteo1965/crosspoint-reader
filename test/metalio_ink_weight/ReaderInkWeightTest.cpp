// Match the Arduino macro visible to TtfEpdFont on the firmware build.
#ifndef DEFAULT
#define DEFAULT 1
#endif
#include "ReaderInkWeight.h"

#include <cassert>
#include <cstdio>

int main() {
  using namespace readerInkWeight;
  for (int a = 0; a <= 255; ++a) {
    const auto alpha = static_cast<uint8_t>(a);
    assert(adjust(alpha, kOriginalLevel) == alpha);
    assert(quantize(alpha, kOriginalLevel, true) == (a < 64 ? 0 : a < 128 ? 1 : a < 192 ? 2 : 3));
    assert(quantize(alpha, kOriginalLevel, false) == (a >= 128 ? 1 : 0));
    assert(adjust(alpha, 255) == alpha);
    for (uint8_t l = 1; l < kLevelCount; ++l) {
      assert(adjust(alpha, l) >= adjust(alpha, l - 1));
      assert(quantize(alpha, l, true) >= quantize(alpha, l - 1, true));
    }
  }
  for (uint8_t l = 0; l < kLevelCount; ++l) {
    assert(adjust(0, l) == 0 && adjust(255, l) == 255);
    assert(quantize(0, l, true) == 0 && quantize(255, l, true) == 3);
    for (int a = 1; a < 256; ++a) {
      assert(adjust(static_cast<uint8_t>(a), l) >= adjust(static_cast<uint8_t>(a - 1), l));
    }
  }
  assert(quantize(48, 4, true) == 1 && quantize(48, kOriginalLevel, true) == 0);
  assert(quantize(80, 0, true) == 0 && quantize(80, kOriginalLevel, true) == 1);
  std::puts("Reader TTF ink-weight quantization: PASS");
}
