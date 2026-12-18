#pragma once

#include <FreeInkUI.h>
#include <I18n.h>

#include <cstdint>

#include "HungarianKeyboardLayout.h"

namespace keyboard_layouts {

struct LayoutInfo {
  freeink::ui::KeyboardLayoutId id;
  Language language;
};

// Custom Hungarian layout ID follows the SDK built-ins through GreekEl (0..10).
inline constexpr freeink::ui::KeyboardLayoutId HUNGARIAN_ID =
    static_cast<freeink::ui::KeyboardLayoutId>(127);

// The legacy table positions are persisted bits, including Hungarian at bit 10.
// A reduced menu must keep those assignments.
inline constexpr LayoutInfo ALL[] = {
    {freeink::ui::KeyboardLayoutId::QwertyEn, Language::EN},
#if !defined(HU_METALIO_SIZE_OPTIMIZED)
    {freeink::ui::KeyboardLayoutId::AzertyFr, Language::FR},
    {freeink::ui::KeyboardLayoutId::QwertzDe, Language::DE},
    {freeink::ui::KeyboardLayoutId::SpanishEs, Language::ES},
    {freeink::ui::KeyboardLayoutId::CyrillicRu, Language::RU},
    {freeink::ui::KeyboardLayoutId::CyrillicUk, Language::UK},
    {freeink::ui::KeyboardLayoutId::CyrillicBe, Language::BE},
    {freeink::ui::KeyboardLayoutId::CyrillicKk, Language::KK},
    {freeink::ui::KeyboardLayoutId::HebrewIl, Language::HE},
    {freeink::ui::KeyboardLayoutId::ArabicAr, Language::AR},
#endif
    {HUNGARIAN_ID, Language::HU},
};
inline constexpr uint8_t COUNT = sizeof(ALL) / sizeof(ALL[0]);
static_assert(COUNT <= 16, "keyboard layout mask is uint16_t");

#if defined(HU_METALIO_SIZE_OPTIMIZED)
inline constexpr uint16_t bitAt(const uint8_t i) {
  return i == 0 ? uint16_t{1} : i == 1 ? uint16_t{1u << 10} : uint16_t{0};
}
inline constexpr uint16_t LATIN_BITS = bitAt(0) | bitAt(1);
static_assert(COUNT == 2 && LATIN_BITS == 0x401);
#else
inline constexpr uint16_t bitAt(const uint8_t i) { return static_cast<uint16_t>(1u << i); }
// Symbol layers have no Latin letters, so credentials and URLs require at
// least one of these layouts to remain enabled.
inline constexpr uint16_t LATIN_BITS = bitAt(0) | bitAt(1) | bitAt(2) | bitAt(3) | bitAt(10);
#endif

uint16_t enabled();
freeink::ui::KeyboardLayoutId startingLayout();
freeink::ui::KeyboardLayoutId next(freeink::ui::KeyboardLayoutId current);

}  // namespace keyboard_layouts


// Hungarian Edition adapter: keep the upstream FreeInkUI tables untouched and
// route only our custom layout ID to the Picco Hungarian table.
namespace freeink::ui {
inline const KeyboardLayout& builtinKeyboardLayoutHuPicco(const KeyboardLayoutId id,
    const bool shifted = false, const bool symbols = false,
    const bool numberRow = false, const bool langKey = false) {
  if (id == keyboard_layouts::HUNGARIAN_ID) {
    (void)numberRow;
    return keyboard_layouts::hu_keyboard::layout(shifted, symbols, langKey);
  }
  return builtinKeyboardLayout(id, shifted, symbols, numberRow, langKey);
}

inline const char* keyboardAltOutputHuPicco(const KeyboardLayout& layout, const int16_t value) {
  if (const char* out = keyboard_layouts::hu_keyboard::altOutputFor(layout, value)) return out;
  return keyboardAltOutputFor(layout, value);
}
}  // namespace freeink::ui
