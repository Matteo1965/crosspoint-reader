#include "HeadingSpacing.h"
#include "ReaderRenderSpec.h"

#include <cassert>
#include <cstdio>

int main() {
  using headingSpacing::bottomGap;
  using headingSpacing::normalize;
  constexpr int expected[] = {0, 8, 16, 24, 32, 40, 48, 64};
  for (unsigned i = 0; i < 8; ++i) {
    const auto percent = headingSpacing::kOptions[i];
    assert(normalize(percent) == percent);
    assert(bottomGap(32, true, false, percent, 100) == expected[i]);
    assert(bottomGap(32, true, false, percent, 255) == expected[i]);
    assert(bottomGap(32, false, false, percent, 100) == 16);
    assert(bottomGap(32, true, true, percent, 100) == 16);
    assert(bottomGap(32, false, true, percent, 255) == 0);
  }
  assert(normalize(175) == 100 && normalize(-1) == 100 && normalize(256) == 100);
  assert(bottomGap(31, true, false, 25, 100) == 8);
  assert(bottomGap(31, true, false, 100, 25) == 31);
  assert(bottomGap(31, false, false, 200, 25) == 4);
  ReaderRenderSpec spec;
  const auto embeddedSignature = readerRenderSpecSignature(spec);
  spec.headingSpacingPercent = 200;
  assert(readerRenderSpecSignature(spec) == embeddedSignature);
  spec.embeddedStyle = false;
  const auto customSignature = readerRenderSpecSignature(spec);
  spec.headingSpacingPercent = 100;
  assert(readerRenderSpecSignature(spec) != customSignature);
  std::puts("Heading spacing: PASS");
}
