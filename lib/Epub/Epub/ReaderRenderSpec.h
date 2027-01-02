#pragma once
#include <cstdint>

// Which book-embedded (@font-face) fonts replace the reader font. Accents keeps the
// reader font wherever the book uses its body font.
enum class PublisherFonts : uint8_t { Off = 0, Accents = 1, All = 2 };

// The resolved text-rendering configuration a reader hands to the layout
// engine. Section-cache validation keys on every field: a section file built
// with a different spec is discarded and rebuilt.
//
// Build one via CrossPointSettings::readerRenderSpec(width, height), which
// fills every field: the settings-derived ones from the store, the viewport
// from the caller. Taking the viewport as arguments is what keeps a spec from
// existing in a half-filled state — the 0 defaults below are a last-resort
// backstop (a 0x0 viewport lays out nothing), not an invitation to omit it.
struct ReaderRenderSpec {
  int fontId = 0;
  float lineCompression = 1.0f;  // Multiplier of font size in pixels, independent of advanceY.
  uint8_t extraParagraphSpacing = 255;
  uint8_t headingSpacingBeforePercent = 0;
  uint8_t headingSpacingPercent = 0;
  uint8_t headingSizePercent = 0;
  bool fixedDialogueSpacing = false;
  bool widowOrphanControl = false;
  uint8_t paragraphIndentSpaces = 2;
  int8_t characterSpacing = 0;
  uint8_t wordSpacingPercent = 100;
  uint16_t opticalMarginPixels = 0;
  bool optimizeLetterSpacing = false;
  uint8_t letterSpacingOptimizationThreshold = 150;
  uint8_t paragraphAlignment = 0;
  uint16_t viewportWidth = 0;
  uint16_t viewportHeight = 0;
  bool hyphenationEnabled = false;
  uint8_t hungarianMinPrefix = 2;
  uint8_t hungarianMinSuffix = 2;
  bool softHyphenEnabled = false;
  bool embeddedStyle = true;
  bool selectiveStyle = false;
  uint8_t imageRendering = 0;
  bool focusReadingEnabled = false;
  PublisherFonts publisherFonts = PublisherFonts::Off;
};

// Stable signature for clipping anchors. Page-local word ordinals are valid
// only for the exact layout that produced them.
inline uint32_t readerRenderSpecSignature(const ReaderRenderSpec& spec) {
  uint32_t signature = 2166136261U;
  const auto mix = [&signature](const uint32_t value) {
    signature ^= value;
    signature *= 16777619U;
  };
  // Bump when the same spec values lay out differently, so old clipping word ranges stop matching.
  constexpr uint32_t LAYOUT_SIGNATURE_VERSION = 10;
  mix(LAYOUT_SIGNATURE_VERSION);
  mix(static_cast<uint32_t>(spec.fontId));
  mix(static_cast<uint32_t>(spec.lineCompression * 1000.0f));
  mix(spec.extraParagraphSpacing);
  mix(spec.fixedDialogueSpacing);
  mix(spec.widowOrphanControl);
  mix(static_cast<uint8_t>(spec.characterSpacing));
  mix(spec.wordSpacingPercent);
  mix(spec.opticalMarginPixels);
  mix(spec.optimizeLetterSpacing);
  mix(spec.letterSpacingOptimizationThreshold);
  mix(spec.paragraphAlignment);
  mix(spec.viewportWidth);
  mix(spec.viewportHeight);
  mix(spec.hyphenationEnabled);
  mix(spec.hungarianMinPrefix);
  mix(spec.hungarianMinSuffix);
  mix(spec.softHyphenEnabled);
  mix(spec.embeddedStyle);
  // Preserve the signature of unchanged embedded-style layouts.
  if (!spec.embeddedStyle) {
    mix(spec.headingSpacingBeforePercent);
    mix(spec.headingSpacingPercent);
  }
  mix(spec.imageRendering);
  mix(spec.focusReadingEnabled);
  mix(static_cast<uint8_t>(spec.publisherFonts));
  // Preserve exact existing layout signatures when neither new feature is active.
  if (spec.selectiveStyle) mix(0x5354594CU);
  if (spec.headingSizePercent != 0) mix(0x48440000U | spec.headingSizePercent);
  return signature == 0 ? 1 : signature;
}
