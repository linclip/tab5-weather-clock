#!/usr/bin/env python3
# Geolonia japanese-addresses (latest.csv, CC BY 4.0, 元データ: 国土交通省
# 位置参照情報) の大字レベルデータから、市区町村レベルの代表点を求めて
# ファームウェア用のヘッダ include/cities_jp.h を生成する。
#
# 方針:
#  - 政令指定都市の区は市に統合する (例: 札幌市中央区 → 札幌市)
#  - 東京の特別区は独立した自治体なのでそのまま残す
#  - 代表点は、その自治体の大字代表点群のバウンディングボックス中心に
#    最も近い実在の点 (自治体の内側にあることが保証される)
import csv, math, re, sys
from collections import OrderedDict

SRC = "data/geolonia_latest.csv"
OUT = "include/cities_jp.h"

ward_re = re.compile(r"^(.+?市).+区$")

groups = OrderedDict()  # key -> {pref, name, code, points:[(lat,lon)]}
with open(SRC, encoding="utf-8") as f:
    r = csv.DictReader(f)
    for row in r:
        try:
            lat = float(row["緯度"]); lon = float(row["経度"])
        except (TypeError, ValueError):
            continue
        pref_code = row["都道府県コード"]
        pref_name = row["都道府県名"]
        code = row["市区町村コード"]
        name = row["市区町村名"]
        m = ward_re.match(name)
        if m:
            name = m.group(1)          # 政令市の区 → 市に統合
            key = (pref_code, "city:" + name)
        else:
            key = (pref_code, code)
        g = groups.get(key)
        if g is None:
            g = groups[key] = {"pref_code": pref_code, "pref": pref_name,
                               "name": name, "code": code, "points": []}
        g["points"].append((lat, lon))

towns = []          # (pref_code, pref_name, name, lat, lon, code)
for g in groups.values():
    pts = g["points"]
    clat = (min(p[0] for p in pts) + max(p[0] for p in pts)) / 2
    clon = (min(p[1] for p in pts) + max(p[1] for p in pts)) / 2
    rep = min(pts, key=lambda p: (p[0] - clat) ** 2 + (p[1] - clon) ** 2)
    towns.append((g["pref_code"], g["pref"], g["name"], rep[0], rep[1], g["code"]))

towns.sort(key=lambda t: (t[0], t[5]))

prefs = []
cur = None
for t in towns:
    if cur is None or cur["name"] != t[1]:
        cur = {"name": t[1], "start": len([x for x in towns[:towns.index(t)]]) if False else None, "count": 0}
        prefs.append(cur)
    cur["count"] += 1
# start を計算し直す
pos = 0
for p in prefs:
    p["start"] = pos
    pos += p["count"]

print(f"都道府県: {len(prefs)}  市区町村: {len(towns)}")
for p in prefs:
    print(f'  {p["name"]}: {p["count"]}')
for spot in ["札幌市", "新宿区", "小笠原村", "白馬村", "那覇市", "軽井沢町", "横浜市", "京都市", "奥多摩町", "檜原村"]:
    hit = [t for t in towns if t[2] == spot]
    for h in hit:
        print(f"  SPOT {h[1]} {h[2]}: {h[3]:.4f}, {h[4]:.4f}")

with open(OUT, "w", encoding="utf-8") as f:
    f.write("// cities_jp.h — 全国市区町村データ (自動生成: tools/gen_cities.py)\n")
    f.write("// 出典: Geolonia 住所データ (CC BY 4.0) / 元データ: 国土交通省 位置参照情報\n")
    f.write("// 政令指定都市は市単位 (区は統合)、東京の特別区は個別に収録。\n")
    f.write("// 代表座標は自治体内の大字代表点から求めた代表点 (天気予報用)。\n")
    f.write("#pragma once\n#include <stdint.h>\n\n")
    f.write("struct TownEntry { const char* name; float lat; float lon; };\n")
    f.write("struct PrefEntry { const char* name; uint16_t start; uint16_t count; };\n\n")
    f.write("static const TownEntry TOWNS_JP[] = {\n")
    for t in towns:
        f.write(f'  {{"{t[2]}", {t[3]:.4f}f, {t[4]:.4f}f}},\n')
    f.write("};\n\n")
    f.write("static const PrefEntry PREFS_JP[47] = {\n")
    for p in prefs:
        f.write(f'  {{"{p["name"]}", {p["start"]}, {p["count"]}}},\n')
    f.write("};\n\n")
    f.write(f"static const int TOWNS_JP_COUNT = {len(towns)};\n")
print("wrote", OUT)
