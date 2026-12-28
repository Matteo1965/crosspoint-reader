#include "PageBreakRules.h"
#include "ReaderRenderSpec.h"

#include <cassert>
#include <cstdio>

int main() {
  using pageBreakRules::choose;
  const auto expect = [](size_t p, int remaining, size_t h, bool isHeading, bool protect,
                         size_t total, size_t paragraph, bool control = true) {
    const auto plan = choose(p, remaining, h, isHeading, protect, control);
    assert(plan.lines == total && plan.paragraphLines == paragraph);
  };
  expect(0, 4, 2, false, true, 2, 0);  // heading alone
  expect(1, 4, 2, false, true, 3, 1);  // heading + one body line
  expect(2, 4, 2, false, true, 0, 0);  // already two body lines
  expect(1, -1, 0, false, true, 1, 1); // orphan even with unknown paragraph end
  expect(1, 0, 0, false, true, 1, 1);  // two-line paragraph
  expect(2, 0, 0, false, true, 2, 2);  // whole three-line paragraph
  expect(3, 0, 0, false, true, 1, 1);  // 4 lines split into two + two
  expect(6, 0, 0, false, true, 1, 1);  // long paragraph, final widow
  expect(4, 1, 0, false, true, 0, 0);  // two lines next page
  expect(2, 0, 2, false, true, 4, 2);  // 3-line body with heading
  expect(3, 0, 2, false, true, 1, 1);  // two body lines remain with heading
  expect(3, 2, 0, true, true, 3, 3);   // multiline heading
  expect(3, 2, 1, true, true, 4, 3);   // consecutive headings
  expect(1, 0, 0, false, false, 0, 0); // protected content fallback
  expect(0, 0, 1, false, false, 1, 0); // heading preceding nontext content
  expect(1, -1, 0, false, true, 0, 0, false);  // orphan allowed
  expect(1, 0, 0, false, true, 0, 0, false);   // two-line paragraph may split
  expect(2, 0, 0, false, true, 0, 0, false);   // three-line paragraph may split
  expect(6, 0, 0, false, true, 0, 0, false);   // widow allowed
  expect(0, 4, 2, false, true, 2, 0, false);   // heading still kept with first text line
  expect(1, 4, 2, false, true, 0, 0, false);   // heading already has a companion
  expect(3, 2, 0, true, true, 3, 3, false);    // multiline heading still protected
  expect(3, 2, 1, true, true, 4, 3, false);    // consecutive headings still protected
  expect(0, 0, 1, false, false, 1, 0, false); // heading before nontext content
  ReaderRenderSpec spec;
  assert(!spec.widowOrphanControl);
  const auto offSignature = readerRenderSpecSignature(spec);
  spec.widowOrphanControl = true;
  assert(readerRenderSpecSignature(spec) != offSignature);
  spec.widowOrphanControl = false;
  assert(readerRenderSpecSignature(spec) == offSignature);
  std::puts("Page break rules: PASS");
}
