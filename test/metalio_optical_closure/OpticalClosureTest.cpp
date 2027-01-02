#include "OpticalLineCorrection.h"

#include <cassert>
#include <cstdio>

int main() {
  using namespace OpticalLineCorrection;
  // Regular, bold, italic and bold italic, but not decoration or scaled styles.
  for (int face = 0; face < 4; ++face) assert(isPlainFace(static_cast<uint8_t>(face)));
  for (int style = 4; style < 256; ++style) assert(!isPlainFace(static_cast<uint8_t>(style)));

  // Last word's painted right edge is short by three pixels.
  assert(missingInkPixels(600, 570, 30, 3) == 3);
  assert(missingInkPixels(600, 570, 30, 0) == 0);
  // Negative inset represents a true italic overhang, not a missing glyph.
  assert(missingInkPixels(600, 570, 30, -3) == 0);
  assert(missingInkPixels(600, 565, 30, -3) == 2);
  static_assert(MAX_INK_CORRECTION_PX == 16);
  assert(missingInkPixels(600, 565, 30, 3) == 8);
  assert(missingInkPixels(600, 564, 30, 3) == 9);
  assert(missingInkPixels(600, 561, 30, 3) == 12);
  assert(missingInkPixels(600, 560, 30, 3) == 13);
  assert(missingInkPixels(600, 557, 30, 3) == 16);
  assert(missingInkPixels(600, 556, 30, 3) == 0);
  assert(missingInkPixels(600, 553, 30, 3) == 0);

  // The added pixels always sum exactly to the correction, even with more gaps than pixels.
  for (int gaps = 1; gaps <= 16; ++gaps) {
    for (int extra = 1; extra <= MAX_INK_CORRECTION_PX; ++extra) {
      int total = 0;
      for (int slot = 0; slot < gaps; ++slot) total += extraForSlot(slot, gaps, extra);
      assert(total == extra);
    }
  }
  std::puts("Optical closure: PASS");
}
