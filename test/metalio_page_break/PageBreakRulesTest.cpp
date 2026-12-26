#include "PageBreakRules.h"

#include <cassert>
#include <cstdio>

int main() {
  using pageBreakRules::choose;
  const auto expect = [](size_t p, int remaining, size_t h, bool isHeading, bool protect,
                         size_t total, size_t paragraph) {
    const auto plan = choose(p, remaining, h, isHeading, protect);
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
  std::puts("Page break rules: PASS");
}
