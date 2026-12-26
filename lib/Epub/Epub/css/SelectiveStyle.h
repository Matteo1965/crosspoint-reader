#pragma once

#include "CssStyle.h"

// Keep semantic formatting, but not publisher typography or page geometry.
inline CssStyle selectiveStyle(const CssStyle& source, bool heading, CssTextAlign userAlignment) {
  CssStyle result;
  result.fontStyle = source.fontStyle;
  result.defined.fontStyle = source.defined.fontStyle;
  result.fontWeight = source.fontWeight;
  result.defined.fontWeight = source.defined.fontWeight;
  result.textDecoration = source.textDecoration;
  result.defined.textDecoration = source.defined.textDecoration;
  result.direction = source.direction;
  result.defined.direction = source.defined.direction;
  result.verticalAlign = source.verticalAlign;
  result.defined.verticalAlign = source.defined.verticalAlign;
  result.display = source.display;
  result.defined.display = source.defined.display;
  result.listStyleType = source.listStyleType;
  result.defined.listStyleType = source.defined.listStyleType;
  result.smallCaps = source.smallCaps;
  result.defined.smallCaps = source.defined.smallCaps;
  result.preserveWhitespace = source.preserveWhitespace;
  result.defined.whiteSpace = source.defined.whiteSpace;
  result.imageWidth = source.imageWidth;
  result.defined.imageWidth = source.defined.imageWidth;
  result.imageHeight = source.imageHeight;
  result.defined.imageHeight = source.defined.imageHeight;
  // An explicit non-centered declaration cancels inherited centering but
  // does not override the reader's own alignment.
  if (source.hasTextAlign()) {
    result.textAlign = source.textAlign == CssTextAlign::Center
                           ? CssTextAlign::Center
                           : (userAlignment == CssTextAlign::None ? CssTextAlign::Justify : userAlignment);
    result.defined.textAlign = 1;
  }
  // Heading hierarchy can retain its original size unless independently overridden.
  if (heading && source.hasFontSize()) {
    result.fontSize = source.fontSize;
    result.defined.fontSize = 1;
  }
  return result;
}
