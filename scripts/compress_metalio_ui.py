"""Losslessly encode the existing native Metalio 2-bit UI glyphs as DEFLATE groups."""

import argparse
import importlib.util
import json
from pathlib import Path
import re
import zlib

FACES = (
    "ubuntu_12_regular_2bit",
    "ubuntu_15_regular_2bit",
    "ubuntu_15_bold_2bit",
    "ubuntu_18_regular_2bit",
    "ubuntu_18_bold_2bit",
)
# Large enough for common Latin labels to share a hot group, bounded for PSRAM.
GROUP_LIMIT = 16384


def to_aligned(packed, width, height):
    stride = (width + 3) // 4
    aligned = bytearray(stride * height)
    for y in range(height):
        for x in range(width):
            p = y * width + x
            pixel = (packed[p // 4] >> (6 - 2 * (p % 4))) & 3
            aligned[y * stride + x // 4] |= pixel << (6 - 2 * (x % 4))
    return aligned


def to_packed(aligned, width, height):
    stride = (width + 3) // 4
    packed = bytearray((width * height + 3) // 4)
    for y in range(height):
        for x in range(width):
            p = y * width + x
            pixel = (aligned[y * stride + x // 4] >> (6 - 2 * (x % 4))) & 3
            packed[p // 4] |= pixel << (6 - 2 * (p % 4))
    return packed


def encode_face(source, name):
    bitmap = re.search(
        rf"static const uint8_t {name}Bitmaps\[(\d+)\] = \{{\n(.*?)^\}};",
        source, re.M | re.S,
    )
    glyphs = re.search(rf"static const EpdGlyph {name}Glyphs\[\] = \{{\n(.*?)^\}};", source, re.M | re.S)
    descriptor = re.search(rf"static const EpdFontData {name} = \{{\n(.*?)^\}};", source, re.M | re.S)
    if not bitmap or not glyphs or not descriptor:
        raise ValueError(f"{name}: unexpected font source")
    original = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})\b", bitmap[2]))
    if len(original) != int(bitmap[1]):
        raise ValueError(f"{name}: bitmap length mismatch")
    rows = []
    for line in glyphs[1].splitlines():
        # Keep dimensions/advance/bearings/packed length, rewrite only bitmap offsets.
        match = re.fullmatch(r"\s*\{\s*(-?\d+(?:,\s*-?\d+){6})\s*\},\s*(?://.*)?", line)
        if not match:
            raise ValueError(f"{name}: unexpected glyph row: {line}")
        rows.append(list(map(int, match[1].split(","))))
    if not rows:
        raise ValueError(f"{name}: no glyphs")

    compressed = bytearray()
    groups = []
    aligned = bytearray()
    originals = []
    first = 0
    packed_offset = 0
    updated = []

    def flush():
        nonlocal aligned, first, originals, packed_offset
        if not originals:
            return
        encoder = zlib.compressobj(level=9, wbits=-15)
        encoded = encoder.compress(aligned) + encoder.flush()
        decoded = zlib.decompress(encoded, -15)
        if decoded != aligned:
            raise ValueError(f"{name}: DEFLATE round trip mismatch")
        cursor = 0
        for width, height, expected in originals:
            length = ((width + 3) // 4) * height
            if to_packed(decoded[cursor:cursor + length], width, height) != expected:
                raise ValueError(f"{name}: glyph pixel round trip mismatch")
            cursor += length
        if cursor != len(decoded):
            raise ValueError(f"{name}: group size mismatch")
        groups.append((len(compressed), len(encoded), len(aligned), len(originals), first))
        compressed.extend(encoded)
        first += len(originals)
        aligned = bytearray()
        originals = []
        packed_offset = 0

    for row in rows:
        width, height, _, _, _, length, offset = row
        if length != (width * height + 3) // 4 or offset < 0 or offset + length > len(original):
            raise ValueError(f"{name}: invalid glyph bitmap bounds")
        packed = original[offset:offset + length]
        data = to_aligned(packed, width, height)
        if len(data) > GROUP_LIMIT:
            raise ValueError(f"{name}: glyph exceeds group limit")
        if originals and len(aligned) + len(data) > GROUP_LIMIT:
            flush()
        updated.append(row[:6] + [packed_offset])
        originals.append((width, height, packed))
        aligned.extend(data)
        packed_offset += length
    flush()
    if first != len(rows) or len(compressed) >= len(original):
        raise ValueError(f"{name}: incomplete or non-beneficial compression")

    bitmap_text = f"static const uint8_t {name}Bitmaps[{len(compressed)}] = {{\n"
    bitmap_text += "".join(
        "    " + ", ".join(f"0x{x:02X}" for x in compressed[i:i + 16]) + ",\n"
        for i in range(0, len(compressed), 16)
    ) + "};"
    glyph_text = f"static const EpdGlyph {name}Glyphs[] = {{\n"
    glyph_text += "".join("    { " + ", ".join(map(str, row)) + " },\n" for row in updated) + "};"
    groups_text = f"static const EpdFontGroup {name}Groups[] = {{\n"
    groups_text += "".join("    { " + ", ".join(map(str, group)) + " },\n" for group in groups) + "};\n\n"
    descriptor_text, count = re.subn(
        r"(\n\s*true,\n\s*)nullptr,\n\s*0,\n\s*nullptr,",
        rf"\g<1>{name}Groups,\n    {len(groups)},\n    nullptr,",
        descriptor[0], count=1,
    )
    if count != 1:
        raise ValueError(f"{name}: expected an uncompressed 2-bit descriptor")
    result = source.replace(bitmap[0], bitmap_text).replace(glyphs[0], glyph_text)
    result = result.replace(descriptor[0], groups_text + descriptor_text)
    stats = {
        "face": name, "glyphs": len(rows), "original_bitmap": len(original),
        "compressed_bitmap": len(compressed), "group_count": len(groups),
        "largest_aligned_group": max(g[2] for g in groups),
        "pixel_roundtrip": "pass",
    }
    return result, stats


def generate(project, output):
    base = project / "lib/EpdFont"
    # Reuse the existing compact glyph representation (including packed offsets).
    spec = importlib.util.spec_from_file_location("share_builtin_tables", base / "scripts/share_builtin_tables.py")
    sharing = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(sharing)
    output.mkdir(parents=True, exist_ok=True)
    stats = []
    for name in FACES:
        source = (base / "builtinFonts" / (name + ".h")).read_text(encoding="utf-8")
        result, record = encode_face(source, name)
        result = sharing.compact_glyphs(name, result)
        sharing.write_changed(output / (name + ".h"), result)
        stats.append(record)
        print(f"Metalio UI {name}: {record['original_bitmap']} -> {record['compressed_bitmap']} bitmap bytes; "
              f"{record['glyphs']} glyphs verified losslessly")
    sharing.write_changed(output.parent / "font-compression.json", json.dumps(stats, indent=2) + "\n")
    return stats


try:
    Import("env")  # PlatformIO/SCons
except NameError:
    if __name__ == "__main__":
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument("project", type=Path)
        parser.add_argument("output", type=Path)
        args = parser.parse_args()
        generate(args.project, args.output)
else:
    project = Path(env.subst("$PROJECT_DIR"))
    build = Path(env.subst("$BUILD_DIR"))
    generate(project, build / "metalio_ui_fonts")
    env.Append(CPPPATH=[str(build)])
