#!/usr/bin/env python3
# 滑らかな文字 (VLWフォント) の生成スクリプト
#
# 時計と現在気温の大きな数字用に、Noto Sans CJK JP から
# 数字・コロン・マイナス・℃ だけを抜き出した VLW フォントを作る。
# VLW の形式は LovyanGFX の FontVLW 実装に合わせてある:
#   ヘッダ 24 バイト (uint32 BE × 6): 個数, 版, サイズ, 予備, ascent, descent
#   字形レコード 28 バイト (uint32 BE × 7): unicode, 高さ, 幅, xAdvance, dY, dX, 予備
#   その後に字形ビットマップ (幅×高さ、グレースケール) が続く
#   字形は unicode 昇順に並べること (ライブラリが二分探索するため)
#
# 出力: ../include/font_vlw.h

import os
import struct
from PIL import Image, ImageDraw, ImageFont

BASE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = os.path.join(BASE, "include", "font_vlw.h")
TTF = "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"
TTF_INDEX = 0  # Noto Sans CJK JP

GLYPHS = [0x2D, 0x3A, 0x2103] + list(range(0x30, 0x3A))  # - : ℃ 0-9
GLYPHS.sort()

FONTS = [("VLW_CLOCK", 120), ("VLW_TEMP", 80), ("VLW_SEC", 40)]


def build_vlw(size):
    font = ImageFont.truetype(TTF, size, index=TTF_INDEX)
    records = []
    bitmaps = []
    max_ascent = 0
    max_descent = 0
    for cp in GLYPHS:
        ch = chr(cp)
        img = Image.new("L", (size * 3, size * 3), 0)
        dr = ImageDraw.Draw(img)
        pen_x = size
        base_y = size
        dr.text((pen_x, base_y), ch, font=font, fill=255, anchor="ls")
        bbox = img.getbbox()
        if bbox is None:  # 空白字形
            records.append((cp, 0, 0, round(font.getlength(ch)), 0, 0))
            bitmaps.append(b"")
            continue
        x0, y0, x1, y1 = bbox
        w, h = x1 - x0, y1 - y0
        dx = x0 - pen_x
        dy = base_y - y0  # ベースラインから字形上端までの距離
        adv = round(font.getlength(ch))
        assert w <= 255 and adv <= 255, (ch, w, adv)
        assert -128 <= dx <= 127, (ch, dx)
        records.append((cp, h, w, adv, dy, dx))
        bitmaps.append(img.crop(bbox).tobytes())
        max_ascent = max(max_ascent, dy)
        max_descent = max(max_descent, h - dy)
    out = bytearray()
    out += struct.pack(">6I", len(records), 11, size, 0, max_ascent, max_descent)
    for (cp, h, w, adv, dy, dx) in records:
        out += struct.pack(">7I", cp, h, w, adv,
                           dy & 0xFFFFFFFF, dx & 0xFFFFFFFF, 0)
    for bm in bitmaps:
        out += bm
    digit_adv = records[GLYPHS.index(0x30)][3]
    return bytes(out), max_ascent, max_descent, digit_adv


def main():
    lines = []
    lines.append("// 滑らかな数字フォント (VLW形式、自動生成: tools/gen_vlw.py)")
    lines.append("// 出典: Noto Sans CJK JP (SIL Open Font License 1.1)")
    lines.append("// 収録字形: 0-9, ':', '-', '℃' の13字")
    lines.append("#pragma once")
    lines.append("")
    for name, size in FONTS:
        data, ascent, descent, digit_adv = build_vlw(size)
        print(f"{name}: size={size} bytes={len(data)} ascent={ascent} "
              f"descent={descent} digit_adv={digit_adv}")
        lines.append(f"// {name}: {size}px, ascent={ascent}, descent={descent}")
        lines.append(f"static const uint8_t {name}[] = {{")
        for i in range(0, len(data), 16):
            chunk = ",".join(str(b) for b in data[i:i + 16])
            lines.append("  " + chunk + ",")
        lines.append("};")
        lines.append(f"static const int {name}_ASCENT = {ascent};")
        lines.append(f"static const int {name}_DESCENT = {descent};")
        lines.append(f"static const int {name}_DIGIT_ADV = {digit_adv};")
        lines.append("")
    with open(OUT, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    print("wrote", OUT)


if __name__ == "__main__":
    main()
