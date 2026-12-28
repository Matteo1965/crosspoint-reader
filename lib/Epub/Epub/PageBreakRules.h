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
                       bool incomingHeading, bool protectParagraph, bool widowOrphanControl) {
  size_t paragraphCarry = 0;
  // Heading protection does not depend on widow/orphan control.
  if (protectParagraph && (incomingHeading || widowOrphanControl)) {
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
