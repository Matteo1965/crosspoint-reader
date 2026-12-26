#pragma once

#include <cstddef>

namespace pageBreakRules {
struct Carry {
  size_t lines = 0;
  size_t paragraphLines = 0;
};

// Called only when the incoming line cannot fit. A final single line needs
// one companion; moving an entire two-line tail avoids creating a new orphan.
constexpr Carry choose(size_t paragraphLines, int linesAfterIncoming, size_t headingLines,
                       bool incomingHeading, bool protectParagraph) {
  size_t paragraphCarry = 0;
  if (protectParagraph) {
    if (incomingHeading || paragraphLines == 1) {
      paragraphCarry = paragraphLines;
    } else if (linesAfterIncoming == 0 && paragraphLines > 0) {
      paragraphCarry = paragraphLines <= 2 ? paragraphLines : 1;
    }
  }
  const size_t headingCarry = paragraphCarry == paragraphLines ? headingLines : 0;
  return {paragraphCarry + headingCarry, paragraphCarry};
}
}  // namespace pageBreakRules
