#include <FreeInkUI.h>
#include "KeyboardLayoutSet.h"
#include "CrossPointSettings.h"

#include <cassert>
#include <iostream>

namespace fui = freeink::ui;

static void dump(const fui::KeyboardLayout& layout) {
  std::cout << int(layout.rowCount) << '\n';
  for (uint8_t r = 0; r < layout.rowCount; ++r) {
    const auto& row = layout.rows[r];
    std::cout << int(row.count) << ':' << int(row.insetUnits) << ':' << row.independentKeyWidth << '\n';
    for (uint8_t i = 0; i < row.count; ++i) {
      const auto& key = row.keys[i];
      std::cout << int(key.kind) << ':' << int(key.state) << ':' << key.value << ':' << int(key.widthUnits) << ':'
                << key.enabled << ':' << (key.label ? key.label : "[null]") << ':'
                << (key.output ? key.output : "[null]") << ':' << (key.alt ? key.alt : "[null]") << '\n';
    }
  }
}

int main() {
  for (int flags = 0; flags < 16; ++flags) {
    const bool shift = flags & 1;
    const bool symbols = flags & 2;
    const bool number = flags & 4;
    const bool lang = flags & 8;
    dump(fui::builtinKeyboardLayout(fui::KeyboardLayoutId::QwertyEn, shift, symbols, number, lang));
    fui::KeyboardLayoutBuffer buffer;
    dump(fui::buildKeyboardLayout(buffer, fui::KeyboardLayoutId::QwertyEn, shift, symbols, number, lang));
    dump(fui::builtinKeyboardLayoutHuPicco(keyboard_layouts::HUNGARIAN_ID, shift, symbols, number, lang));
  }
#if defined(HU_METALIO_SIZE_OPTIMIZED)
  assert(keyboard_layouts::COUNT == 2);
  assert(keyboard_layouts::ALL[0].id == fui::KeyboardLayoutId::QwertyEn);
  assert(keyboard_layouts::ALL[1].id == keyboard_layouts::HUNGARIAN_ID);
  I18N.language = Language::HU;
  SETTINGS.keyboardLayouts = 0;
  assert(keyboard_layouts::enabled() == 0x401);
  assert(keyboard_layouts::startingLayout() == keyboard_layouts::HUNGARIAN_ID);
  assert(keyboard_layouts::next(keyboard_layouts::HUNGARIAN_ID) == fui::KeyboardLayoutId::QwertyEn);
  SETTINGS.keyboardLayouts = 0x400;
  assert(keyboard_layouts::enabled() == 0x400);
  assert(keyboard_layouts::startingLayout() == keyboard_layouts::HUNGARIAN_ID);
  SETTINGS.keyboardLayouts = 0x10;
  assert(keyboard_layouts::enabled() == 0x401);
  SETTINGS.keyboardLayouts = 0x11;
  assert(keyboard_layouts::enabled() == 1);
  assert(keyboard_layouts::startingLayout() == fui::KeyboardLayoutId::QwertyEn);
#endif
}
