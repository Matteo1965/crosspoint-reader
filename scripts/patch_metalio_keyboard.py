"""Limit the pinned FreeInkUI keyboard dispatch to English for the Metalio HE build."""

from pathlib import Path
import re

MARKER = "// Metalio HE: compile out the unused expanded and compact keyboard layouts."


def patch(source):
    if MARKER in source:
        return source
    # Keep the original SDK contracts in the non-slim branch for other profiles.
    expanded = """#if defined(HU_METALIO_SIZE_OPTIMIZED)
  (void)id;
  if (symbols) {
    if (langKey) return shifted ? SYMBOL2_LANG_LAYOUT : SYMBOL_LANG_LAYOUT;
    return shifted ? SYMBOL2_LAYOUT : SYMBOL_LAYOUT;
  }
  if (langKey) {
    if (shifted) return numberRow ? EN_SHIFT_LANG_NUM_LAYOUT : EN_SHIFT_LANG_LAYOUT;
    return numberRow ? EN_LANG_NUM_LAYOUT : EN_LANG_LAYOUT;
  }
  if (shifted) return numberRow ? EN_SHIFT_NUM_LAYOUT : EN_SHIFT_LAYOUT;
  return numberRow ? EN_NUM_LAYOUT : EN_LAYOUT;
#else
"""
    pattern = re.compile(
        r"(const KeyboardLayout& builtinKeyboardLayout\([^{]*\{\n)(.*?)(\n\}\n\n(?=const KeyboardLayout& buildKeyboardLayout\())",
        re.S,
    )
    source, count = pattern.subn(lambda m: m[1] + expanded + m[2] + "\n#endif" + m[3], source)
    if count != 1:
        raise RuntimeError("FreeInkUI expanded dispatch changed; refusing to skip keyboard pruning")

    # Also remove the compact locale descriptions; the builder and its buffer
    # keep their original ownership contract for English.
    start = source.index("constexpr CompactLayout COMPACT_LAYOUTS[] = {")
    end = source.index("\nconstexpr const char* COMPACT_DIGITS", start)
    table = source[start:end]
    table, count = re.subn(r"(\n    // AzertyFr\n)", "\n#if !defined(HU_METALIO_SIZE_OPTIMIZED)" + r"\1", table)
    if count != 1:
        raise RuntimeError("FreeInkUI compact layout table changed")
    table, count = re.subn(
        r"(\n\};\n)(static_assert\([\s\S]*?\);)",
        r"\n#endif\1#if defined(HU_METALIO_SIZE_OPTIMIZED)" + "\n"
        'static_assert(sizeof(COMPACT_LAYOUTS) / sizeof(COMPACT_LAYOUTS[0]) == 1, "English only");\n'
        r"#else\n\2\n#endif",
        table,
    )
    if count != 1:
        raise RuntimeError("FreeInkUI compact layout assertion changed")
    source = source[:start] + table + source[end:]
    return MARKER + "\n" + source


try:
    Import("env")  # PlatformIO/SCons
except NameError:
    pass
else:
    path = Path(env.subst("$PROJECT_DIR")) / "freeink-sdk/libs/ui/FreeInkUI/src/FreeInkUI.cpp"
    original = path.read_text(encoding="utf-8")
    updated = patch(original)
    if updated != original:
        path.write_text(updated, encoding="utf-8")
    print("Metalio HE: English SDK keyboard only; custom Hungarian layout retained")
