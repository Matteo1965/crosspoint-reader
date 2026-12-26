#include "ReaderRenderSpec.h"
#include "ReaderStyleOptions.h"
#include "css/SelectiveStyle.h"
#include <cassert>
#include <cstdio>

int main() {
  using namespace readerStyle;
  static_assert(Off == 0 && Full == 1 && Partial == 2);
  for (const auto option : kHeadingSizes) assert(normalizeHeadingSize(option) == option);
  assert(normalizeHeadingSize(-1) == 0 && normalizeHeadingSize(130) == 0);
  CssStyle source;
  source.fontSize = {1.5f, CssUnit::Em};
  source.defined.fontSize = 1;
  source.fontFamily = 42;
  source.defined.fontFamily = 1;
  source.fontStyle = CssFontStyle::Italic;
  source.defined.fontStyle = 1;
  source.fontWeight = CssFontWeight::Bold;
  source.defined.fontWeight = 1;
  source.textAlign = CssTextAlign::Center;
  source.defined.textAlign = 1;
  source.verticalAlign = CssVerticalAlign::Super;
  source.defined.verticalAlign = 1;
  source.display = CssDisplay::None;
  source.defined.display = 1;
  source.marginBottom = {5, CssUnit::Em};
  source.defined.marginBottom = 1;
  source.paddingLeft = {4, CssUnit::Em};
  source.defined.paddingLeft = 1;
  source.textIndent = {3, CssUnit::Em};
  source.defined.textIndent = 1;
  source.pageBreakBefore = true;
  source.defined.pageBreakBefore = 1;
  source.borderTop = {3, CssBorderStyle::Solid};
  source.defined.borderTop = 1;
  source.imageWidth = {50, CssUnit::Percent};
  source.defined.imageWidth = 1;

  auto filtered = selectiveStyle(source, false, CssTextAlign::Justify);
  assert(filtered.hasFontStyle() && filtered.fontStyle == CssFontStyle::Italic);
  assert(filtered.hasFontWeight() && filtered.fontWeight == CssFontWeight::Bold);
  assert(filtered.hasTextAlign() && filtered.textAlign == CssTextAlign::Center);
  assert(filtered.hasVerticalAlign() && filtered.verticalAlign == CssVerticalAlign::Super);
  assert(filtered.hasDisplay() && filtered.display == CssDisplay::None);
  assert(filtered.hasImageWidth() && filtered.imageWidth.value == 50);
  assert(!filtered.hasFontSize() && !filtered.defined.fontFamily && filtered.fontFamily == 0);
  assert(!filtered.hasMarginBottom() && filtered.marginBottom.value == 0);
  assert(!filtered.hasPaddingLeft() && filtered.paddingLeft.value == 0);
  assert(!filtered.hasTextIndent() && !filtered.hasPageBreakBefore() && !filtered.hasVisibleBorder());
  filtered = selectiveStyle(source, true, CssTextAlign::Justify);
  assert(filtered.hasFontSize() && filtered.fontSize.value == 1.5f);
  source.textAlign = CssTextAlign::Right;
  filtered = selectiveStyle(source, false, CssTextAlign::Justify);
  assert(filtered.hasTextAlign() && filtered.textAlign == CssTextAlign::Justify);
  assert(selectiveStyle(source, false, CssTextAlign::Left).textAlign == CssTextAlign::Left);
  assert(selectiveStyle(source, false, CssTextAlign::None).textAlign == CssTextAlign::Justify);

  ReaderRenderSpec spec;
  auto full = readerRenderSpecSignature(spec);
  spec.headingSizePercent = 133;
  assert(readerRenderSpecSignature(spec) != full);
  spec.headingSizePercent = 0;
  spec.embeddedStyle = false;
  auto off = readerRenderSpecSignature(spec);
  spec.selectiveStyle = true;
  assert(readerRenderSpecSignature(spec) != off);
  assert(readerRenderSpecSignature(spec) != full);
  std::puts("Reader style options: PASS");
}
