#pragma once
#include <algorithm>
#include <cstdint>
// X4 HE post-layout optical ink closure, limited to at most 8 px, as in the original X4 Hungarian Edition.
namespace OpticalLineCorrection {
constexpr int MAX_INK_CORRECTION_PX = 8;
inline bool isLatinLetter(uint32_t cp) {
  return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
         (cp >= 0x00C0u && cp <= 0x024Fu);
}
inline int extraForSlot(int slot, int n, int extra) {
  if (n <= 0 || slot < 0 || slot >= n || extra <= 0) return 0;
  return extra / n + ((slot + 1) * (extra % n) / n - slot * (extra % n) / n);
}
} // namespace OpticalLineCorrection
