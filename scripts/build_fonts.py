#!/usr/bin/env python3
# Optional: the generated fonts are already included in src/fonts/.
# Set KJV_FONT_DIR to a folder containing the Crimson Text and Inter fonts.
import os
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
FONT_DIR = os.environ.get("KJV_FONT_DIR", str(ROOT / "fonts"))
def find_font(cands):
    for r in cands:
        p = os.path.join(FONT_DIR, r)
        if os.path.exists(p): return p
    raise FileNotFoundError(cands)

SERIF_REG  = find_font(["Crimson Text/CrimsonText-Regular.ttf", "Literata/Literata-VariableFont_opsz,wght.ttf"])
SERIF_ITAL = find_font(["Crimson Text/CrimsonText-Italic.ttf", "Literata/Literata-Italic-VariableFont_opsz,wght.ttf"])
SERIF_BOLD = find_font(["Crimson Text/CrimsonText-Bold.ttf", "Crimson Text/CrimsonText-SemiBold.ttf", "Literata/Literata-VariableFont_opsz,wght.ttf"])
SANS_VAR   = find_font(["Inter/Inter-VariableFont_opsz,wght.ttf"])

def load_ttf(path, size_px, weight=None):
    f = ImageFont.truetype(path, size_px)
    if weight is not None:
        try:
            axes = f.get_variation_axes()
            vals = []
            for ax in axes:
                tag = ax.get("name", b"")
                tag = tag.decode("utf-8", "ignore").lower() if isinstance(tag, bytes) else str(tag).lower()
                if "weight" in tag: vals.append(weight)
                elif "optical" in tag: vals.append(size_px)
                else: vals.append(ax.get("default", 0))
            if vals: f.set_variation_by_axes(vals)
        except Exception: pass
    return f

FIRST_CHAR, LAST_CHAR = 32, 126

def build_font(name, path, size_px, weight=None, line_mult=1.24):
    font = load_ttf(path, size_px, weight)
    ascent, descent = font.getmetrics()
    line_height = int(round((ascent + descent) * line_mult))
    glyphs, bmp = [], bytearray()
    for code in range(FIRST_CHAR, LAST_CHAR + 1):
        ch = chr(code)
        adv = max(1, int(round(font.getlength(ch))))
        if code == 32:
            glyphs.append((0, 0, 0, 0, max(adv, size_px // 4), 0))
            continue
        bbox = font.getbbox(ch, anchor="ls")
        if not bbox:
            glyphs.append((0, 0, 0, 0, adv, 0))
            continue
        left, top, right, bottom = bbox
        w, h = max(0, right - left), max(0, bottom - top)
        if w == 0 or h == 0:
            glyphs.append((0, 0, 0, 0, adv, 0))
            continue
        img = Image.new("L", (w + 4, h + 4), 0)
        ImageDraw.Draw(img).text((2 - left, 2 - top), ch, fill=255, font=font, anchor="ls")
        px = img.crop((2, 2, 2 + w, 2 + h)).tobytes()
        off = len(bmp)
        n = w * h
        for i in range(0, n, 2):
            hi = min(15, (px[i] + 8) >> 4)
            lo = min(15, (px[i + 1] + 8) >> 4) if (i + 1 < n) else 0
            bmp.append((hi << 4) | lo)
        glyphs.append((off, w, h, left, adv, top))
    return dict(name=name, size_px=size_px, ascent=ascent, descent=descent, line_height=line_height, glyphs=glyphs, bitmap=bytes(bmp))

specs = [
    ("font_read_sm",    SERIF_REG,  18, None, 1.24),
    ("font_read_sm_it", SERIF_ITAL, 18, None, 1.24),
    ("font_read_md",    SERIF_REG,  22, None, 1.24),
    ("font_read_md_it", SERIF_ITAL, 22, None, 1.24),
    ("font_read_lg",    SERIF_REG,  26, None, 1.24),
    ("font_read_lg_it", SERIF_ITAL, 26, None, 1.24),
    ("font_read_xl",    SERIF_REG,  31, None, 1.22),
    ("font_read_xl_it", SERIF_ITAL, 31, None, 1.22),
    ("font_sup_sm",     SANS_VAR,   12, 600,  1.15),
    ("font_sup_lg",     SANS_VAR,   15, 600,  1.15),
    ("font_ui_sm",      SANS_VAR,   14, 500,  1.20),
    ("font_ui_md",      SANS_VAR,   17, 600,  1.20),
    ("font_ui_lg",      SANS_VAR,   21, 700,  1.20),
    ("font_title",      SERIF_BOLD, 28, None, 1.20),
]
fonts = [build_font(*s) for s in specs]
out_h = ROOT / "src/fonts/aa_fonts.h"
out_cpp = ROOT / "src/fonts/aa_fonts.cpp"
with open(out_h, "w") as fh:
    fh.write("#pragma once\n#include <cstdint>\n\n")
    fh.write("struct AAGlyph { uint32_t offset; uint8_t width; uint8_t height; int8_t x_off; uint8_t advance; int8_t y_off; };\n")
    fh.write("struct AAFont { uint8_t first_char; uint8_t last_char; uint8_t ascent; uint8_t descent; uint8_t line_height; const AAGlyph* glyphs; const uint8_t* bitmap; };\n\n")
    for f in fonts:
        fh.write(f"extern const AAFont {f['name']};\n")
total = 0
with open(out_cpp, "w") as fc:
    fc.write('#include "aa_fonts.h"\n\n')
    for f in fonts:
        nm = f["name"]
        bmp = f["bitmap"]
        total += len(bmp) + len(f["glyphs"]) * 12
        fc.write(f"static const uint8_t {nm}_bmp[] = {{\n")
        for i in range(0, len(bmp), 16):
            fc.write("    " + ", ".join(f"0x{b:02X}" for b in bmp[i:i+16]) + ",\n")
        fc.write("};\n\n")
        fc.write(f"static const AAGlyph {nm}_glyphs[] = {{\n")
        for off, w, h, xo, adv, yo in f["glyphs"]:
            fc.write(f"    {{{off}, {w}, {h}, {xo}, {adv}, {yo}}},\n")
        fc.write("};\n\n")
        fc.write(f"const AAFont {nm} = {{{FIRST_CHAR}, {LAST_CHAR}, {f['ascent']}, {f['descent']}, {f['line_height']}, {nm}_glyphs, {nm}_bmp}};\n\n")
print(f"Generated {len(fonts)} 4-bit AA fonts (~{total:,} bytes flash)")
for f in fonts:
    print(f"  {f['name']:18s} size={f['size_px']}px lh={f['line_height']}px bmp={len(f['bitmap']):,}B")
