#!/usr/bin/env python3
# 世界の都市データ (include/cities_world.h) の生成スクリプト
#
# 入力 (data/ フォルダ):
#   cities15000.txt      GeoNames 都市データ (人口15,000以上または首都)
#   countryInfo.txt      GeoNames 国コード→国名
#   admin1CodesASCII.txt GeoNames 行政区画コード→名称 (同名都市の区別用)
# タイムゾーンの POSIX 文字列は /usr/share/zoneinfo の tzfile フッターから取得。
#
# 抽出条件: 人口 50,000 以上、または首都 (feature code = PPLC)
# 出力: ../include/cities_world.h
#
# データ出典: GeoNames (https://www.geonames.org/) CC BY 4.0

import os
import sys
from collections import defaultdict

BASE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
DATA = os.path.join(BASE, "data")
OUT = os.path.join(BASE, "include", "cities_world.h")
ZONEINFO = "/usr/share/zoneinfo"
POP_MIN = 50000


def cstr(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def posix_tz(iana, cache):
    if iana in cache:
        return cache[iana]
    result = None
    path = os.path.join(ZONEINFO, iana)
    try:
        with open(path, "rb") as f:
            data = f.read()
        tail = data.rstrip(b"\n").split(b"\n")[-1].decode("ascii")
        if tail and len(tail) < 64 and " " not in tail:
            result = tail
    except Exception:
        result = None
    cache[iana] = result
    return result


def main():
    # 国コード → 国名
    countries = {}
    with open(os.path.join(DATA, "countryInfo.txt"), encoding="utf-8") as f:
        for line in f:
            if line.startswith("#") or not line.strip():
                continue
            p = line.rstrip("\n").split("\t")
            if len(p) > 4 and p[0] and p[4]:
                countries[p[0]] = p[4]

    # 行政区画コード → 名称 (ASCII)
    admin1 = {}
    with open(os.path.join(DATA, "admin1CodesASCII.txt"), encoding="utf-8") as f:
        for line in f:
            p = line.rstrip("\n").split("\t")
            if len(p) > 2:
                admin1[p[0]] = p[2] or p[1]

    tz_cache = {}
    by_country = defaultdict(list)
    skipped_tz = 0
    skipped_name = 0
    with open(os.path.join(DATA, "cities15000.txt"), encoding="utf-8") as f:
        for line in f:
            p = line.rstrip("\n").split("\t")
            if len(p) < 18:
                continue
            name = p[2] or p[1]
            try:
                name.encode("ascii")
            except UnicodeEncodeError:
                skipped_name += 1
                continue
            if not name:
                skipped_name += 1
                continue
            lat, lon = float(p[4]), float(p[5])
            fcode = p[7]
            cc = p[8]
            pop = int(p[14]) if p[14].isdigit() else 0
            iana = p[17]
            if cc not in countries:
                continue
            if pop < POP_MIN and fcode != "PPLC":
                continue
            if not iana:
                skipped_tz += 1
                continue
            tz = posix_tz(iana, tz_cache)
            if tz is None:
                skipped_tz += 1
                continue
            by_country[cc].append({
                "name": name, "lat": lat, "lon": lon, "pop": pop,
                "tz": tz, "admin": admin1.get(cc + "." + p[10], ""),
            })

    # 同名都市の区別: 同じ国に同名が複数あれば行政区画名を付ける
    for cc, cities in by_country.items():
        seen = defaultdict(int)
        for c in cities:
            seen[c["name"]] += 1
        for c in cities:
            if seen[c["name"]] > 1 and c["admin"]:
                c["name"] = c["name"] + " (" + c["admin"] + ")"

    # TZ テーブル (使われているものだけ)
    tz_list = sorted({c["tz"] for cities in by_country.values() for c in cities})
    tz_idx = {t: i for i, t in enumerate(tz_list)}

    # 国は名前順、都市は人口順
    country_rows = []
    city_rows = []
    for cc in sorted(by_country, key=lambda k: countries[k]):
        cities = sorted(by_country[cc], key=lambda c: (-c["pop"], c["name"]))
        start = len(city_rows)
        for c in cities:
            city_rows.append(c)
        country_rows.append((countries[cc], start, len(cities)))

    longest = max(len(c["name"]) for c in city_rows)
    with open(OUT, "w", encoding="utf-8") as f:
        f.write("// 世界の都市データ (自動生成: tools/gen_cities_world.py)\n")
        f.write("// 出典: GeoNames (https://www.geonames.org/) CC BY 4.0\n")
        f.write("// 抽出条件: 人口 %d 以上、または首都\n" % POP_MIN)
        f.write("// 都市 %d 件 / 国 %d 件 / タイムゾーン %d 種\n" %
                (len(city_rows), len(country_rows), len(tz_list)))
        f.write("#pragma once\n\n")
        f.write("// POSIX TZ 文字列 (サマータイム規則を含む)\n")
        f.write("static const char* const WORLD_TZ[] = {\n")
        for t in tz_list:
            f.write("  %s,\n" % cstr(t))
        f.write("};\n")
        f.write("static const int WORLD_TZ_COUNT = %d;\n\n" % len(tz_list))
        f.write("struct WorldCity { const char* name; float lat; float lon; short tz; };\n")
        f.write("struct WorldCountry { const char* name; int start; short count; };\n\n")
        f.write("static const WorldCity WORLD_CITIES[] = {\n")
        for c in city_rows:
            f.write("  { %s, %.4f, %.4f, %d },\n" %
                    (cstr(c["name"]), c["lat"], c["lon"], tz_idx[c["tz"]]))
        f.write("};\n\n")
        f.write("static const WorldCountry WORLD_COUNTRIES[] = {\n")
        for name, start, count in country_rows:
            f.write("  { %s, %d, %d },\n" % (cstr(name), start, count))
        f.write("};\n")
        f.write("static const int WORLD_COUNTRY_COUNT = %d;\n" % len(country_rows))

    print("cities:", len(city_rows), "countries:", len(country_rows),
          "tz kinds:", len(tz_list))
    print("skipped (tz):", skipped_tz, "skipped (name):", skipped_name)
    print("longest city name:", longest, "chars")
    for probe in ("United States", "United Kingdom", "Japan", "Australia"):
        for name, start, count in country_rows:
            if name == probe:
                print(probe, "->", count, "cities, first:",
                      city_rows[start]["name"],
                      "tz:", city_rows[start]["tz"])


if __name__ == "__main__":
    main()
