#!/usr/bin/env python3
# 設定画面用 VLW フォント (36px) の生成スクリプト
#
# メニュー・ボタン・都市一覧など設定系の文字を、内蔵ビットマップ
# フォントから滑らかな VLW (Noto Sans CJK JP) に置き換えるための
# フォントを作る。収録字は「決まった文字列しか出ない」前提で:
#   - src/main.cpp の文字列リテラル全て (UI文言・天気名・祝日名など)
#   - include/cities_jp.h の地名全て (市区町村・都道府県)
#   - include/cities_world.h の地名全て (ASCII のみ)
#   - ASCII 印字可能文字すべて、ひらがな・カタカナ全て (将来の文言用)
# を集める。SSID のような任意の文字列は対象外 (従来フォントで表示)。
#
# 文言や地名データを変えたら、このスクリプトを再実行すること。
# 出力: ../include/font_vlw_ui.h (VLW_UI, 36px)
# 検証: 字の収録漏れチェックとプレビュー PNG (previews/font_ui_preview.png)

import codecs
import os
import re
import struct
from PIL import Image, ImageDraw, ImageFont

BASE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = os.path.join(BASE, "include", "font_vlw_ui.h")
PREVIEW = os.path.join(BASE, "previews", "font_ui_preview.png")
TTF = "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"
TTF_INDEX = 0  # Noto Sans CJK JP
SIZE = 36
NAME = "VLW_UI"


def literal_chars(path):
    """C ソースの文字列リテラルに現れる文字の集合を返す。"""
    text = open(path, encoding="utf-8").read()
    chars = set()
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', text):
        raw = m.group(1)
        try:
            decoded = codecs.escape_decode(raw.encode("utf-8"))[0].decode("utf-8")
        except Exception:
            decoded = raw
        chars.update(decoded)
    return chars


def collect_glyphs():
    chars = set()
    for rel in ("src/main.cpp", "include/cities_jp.h", "include/cities_world.h"):
        chars |= literal_chars(os.path.join(BASE, rel))
    chars |= {chr(c) for c in range(0x20, 0x7F)}          # ASCII
    chars |= {chr(c) for c in range(0x3041, 0x3097)}      # ひらがな
    chars |= {chr(c) for c in range(0x30A1, 0x30F7)}      # カタカナ
    chars |= {"ー", "〜", "・", "　"}
    chars = {c for c in chars if ord(c) >= 0x20 and ord(c) != 0x7F}
    return sorted(chars)


def build_vlw(glyphs, size):
    font = ImageFont.truetype(TTF, size, index=TTF_INDEX)
    records = []
    bitmaps = []
    max_ascent = 0
    max_descent = 0
    for ch in glyphs:
        cp = ord(ch)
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
        out += struct.pack(">7I", cp, h, w, adv, dy & 0xFFFFFFFF, dx & 0xFFFFFFFF, 0)
    for bm in bitmaps:
        out += bm
    return bytes(out), records


def main():
    glyphs = collect_glyphs()
    data, records = build_vlw(glyphs, SIZE)
    print(f"glyphs: {len(glyphs)}  vlw bytes: {len(data)} ({len(data)/1024:.0f} KB)")

    # 収録漏れチェック: 対象ファイルのリテラル文字が全て入っているか
    need = set()
    for rel in ("src/main.cpp", "include/cities_jp.h", "include/cities_world.h"):
        need |= literal_chars(os.path.join(BASE, rel))
    missing = sorted(c for c in need if c not in glyphs and ord(c) >= 0x20)
    assert not missing, f"missing glyphs: {missing}"
    print("coverage: OK (no missing glyphs)")

    # ヘッダとして書き出し
    with open(OUT, "w", encoding="utf-8") as f:
        f.write("// 設定画面用 VLW フォント (Noto Sans CJK JP 36px、必要字のみ抜粋)\n")
        f.write("// 生成: tools/gen_vlw_ui.py (文言・地名を変えたら再実行すること)\n")
        f.write(f"// 字数: {len(glyphs)}  データ: {len(data)} バイト\n")
        f.write("#pragma once\n#include <stdint.h>\n\n")
        f.write(f"static const uint8_t {NAME}[] = {{\n")
        for i in range(0, len(data), 16):
            f.write("  " + ",".join(str(b) for b in data[i:i + 16]) + ",\n")
        f.write("};\n")
    print("wrote", OUT)

    # プレビュー: 生成した VLW データだけから描き直して形を検証する
    samples = ["都市設定", "接続情報を表示", "南都留郡富士河口湖町", "霧島市",
               "Show connection info", "第2地点を選択"]
    rec = {cp: (h, w, adv, dy, dx) for (cp, h, w, adv, dy, dx) in records}
    off = 24 + len(records) * 28
    offsets = {}
    for (cp, h, w, adv, dy, dx) in records:
        offsets[cp] = off
        off += w * h
    W, line_h, base = 900, 64, 48
    img = Image.new("L", (W, line_h * len(samples)), 255)
    dr = ImageDraw.Draw(img)
    for li, s in enumerate(samples):
        x = 8
        by = li * line_h + base
        for ch in s:
            cp = ord(ch)
            h, w, adv, dy, dx = rec[cp]
            if w and h:
                g = Image.frombytes("L", (w, h), data[offsets[cp]:offsets[cp] + w * h])
                inv = Image.eval(g, lambda v: 255 - v)
                img.paste(inv, (x + dx, by - dy), g)
            x += adv
    os.makedirs(os.path.dirname(PREVIEW), exist_ok=True)
    img.save(PREVIEW)
    print("wrote", PREVIEW)


if __name__ == "__main__":
    main()
