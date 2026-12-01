#!/usr/bin/env python3
"""
Build data/lyrics.ttf: a subset of a CJK font small enough to load into the
ESP32-S3's PSRAM, used by LVGL Tiny TTF for lyrics, titles and artists.

Usage:
    pip install fonttools
    python tools/make_font.py NotoSansSC-Regular.ttf                 # Simplified + Traditional (~3.8 MB)
    python tools/make_font.py NotoSansSC-Regular.ttf --simplified-only  # GB2312 only (~1.5 MB)
    python tools/make_font.py NotoSansSC-Regular.ttf --korean        # + Hangul syllables (larger)

Get the source font from Google Fonts (Noto Sans SC / TC / JP / KR), using a
*static* .ttf from the "static" folder (e.g. NotoSansSC-Regular.ttf).
Aim for an output under ~4 MB on an 8 MB PSRAM board.
"""
import argparse
import os
import sys

try:
    from fontTools import subset
    from fontTools.ttLib import TTFont
except ImportError:
    sys.exit("fontTools missing: pip install fonttools")

RANGES = [
    (0x0020, 0x007E),  # ASCII
    (0x00A0, 0x017F),  # Latin-1 + Latin Extended-A (é, ñ, ü ...)
    (0x2000, 0x206F),  # General punctuation (’ “ ” — … •)
    (0x2190, 0x21FF),  # arrows
    (0x2600, 0x266F),  # misc symbols incl. ♪ ♫
    (0x3000, 0x303F),  # CJK symbols & punctuation
    (0x3040, 0x30FF),  # Hiragana + Katakana
    (0xFF00, 0xFFEF),  # Full-width forms
]


def gb2312_chars():
    out = set()
    for hi in range(0xA1, 0xF8):
        for lo in range(0xA1, 0xFF):
            try:
                out.add(bytes([hi, lo]).decode("gb2312"))
            except UnicodeDecodeError:
                pass
    return out


def big5_chars():
    out = set()
    for hi in range(0xA1, 0xFA):
        for lo in list(range(0x40, 0x7F)) + list(range(0xA1, 0xFF)):
            try:
                out.add(bytes([hi, lo]).decode("big5"))
            except UnicodeDecodeError:
                pass
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("font", help="source .ttf/.otf (static, not variable)")
    ap.add_argument("-o", "--output", default=os.path.join(os.path.dirname(__file__), "..", "data", "lyrics.ttf"))
    ap.add_argument("--simplified-only", action="store_true",
                    help="skip Traditional Chinese (Big5). Smaller, but names like 周杰倫 will show boxes")
    ap.add_argument("--korean", action="store_true", help="add all Hangul syllables (~11k, large)")
    ap.add_argument("--index", type=int, default=0, help="font number inside a .ttc collection")
    ap.add_argument("--extra", default="", help="extra characters to include, e.g. --extra '囧𠮷'")
    args = ap.parse_args()

    cps = set()
    for a, b in RANGES:
        cps.update(range(a, b + 1))
    cps.update(ord(c) for c in gb2312_chars())
    if not args.simplified_only:
        cps.update(ord(c) for c in big5_chars())
    if args.korean:
        cps.update(range(0xAC00, 0xD7A4))
        cps.update(range(0x3130, 0x318F))  # Hangul compatibility jamo
    cps.update(ord(c) for c in args.extra)

    src = TTFont(args.font, fontNumber=args.index)
    if "fvar" in src:
        print("warning: variable font detected - use a static .ttf for best results", file=sys.stderr)
    available = set(src.getBestCmap().keys())
    wanted = cps & available
    print(f"requested {len(cps)} code points, font has {len(wanted)} of them")

    opts = subset.Options()
    opts.layout_features = []          # no OpenType shaping on the device
    opts.hinting = False               # stb_truetype ignores hints
    opts.name_IDs = ["*"]             # keep copyright + licence records (OFL requirement)
    opts.notdef_outline = True
    opts.glyph_names = False
    opts.desubroutinize = True
    sub = subset.Subsetter(opts)
    sub.populate(unicodes=sorted(wanted))
    sub.subset(src)

    out = os.path.abspath(args.output)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    src.save(out)
    size = os.path.getsize(out)
    print(f"wrote {out}: {size/1024/1024:.2f} MB")
    if size > 4.5 * 1024 * 1024:
        print("warning: >4.5 MB - may not fit in PSRAM alongside everything else; drop --korean/--trad", file=sys.stderr)


if __name__ == "__main__":
    main()
