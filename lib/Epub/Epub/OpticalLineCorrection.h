#pragma once
#include <algorithm>
#include <cstdint>
// X4 HE post-layout optical ink closure, limited to at most 12 px.
namespace OpticalLineCorrection {
constexpr int MAX_INK_CORRECTION_PX = 12;
// The low two style bits select the four font faces. Higher bits change the
// painted geometry (decorations, superscript, ruby or small caps).
constexpr bool isPlainFace(uint8_t style) { return style <= 3; }

// The inset is signed: italic glyphs may extend beyond their advance.
constexpr int missingInkPixels(int targetRight, int lastWordX, int renderedAdvance, int inkInset) {
  const int missing = targetRight - (lastWordX + renderedAdvance - inkInset);
  return missing > 0 && missing <= MAX_INK_CORRECTION_PX ? missing : 0;
}

inline bool isLatinLetter(uint32_t cp) {
  return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
         (cp >= 0x00C0u && cp <= 0x024Fu);
}
inline int extraForSlot(int slot, int n, int extra) {
  if (n <= 0 || slot < 0 || slot >= n || extra <= 0) return 0;
  return extra / n + ((slot + 1) * (extra % n) / n - slot * (extra % n) / n);
}
} // namespace OpticalLineCorrection
