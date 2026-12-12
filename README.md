# Tab5 Weather Clock

日本語 | [English](README.en.md)

M5Stack Tab5 用の、2地点表示ができる天気時計です。

*A dual-place weather clock for the M5Stack Tab5.*

![スクリーンショット](docs/screenshot-main.jpg)

*東京（小雨 7℃）＋ Sydney（快晴 22℃）を表示中*

![実機写真](docs/photo-device.jpg)

*実機の様子*

白基調のシンプルな画面に、大きな時計と2つの地点の天気をまとめて表示します。設定はすべて Tab5 本体の画面で完結し、設定値は microSD カードに保存されます。

## 特徴

- **大きな時計**：NTP 同期の時刻を秒まで滑らかなフォントで表示。日付・曜日つきで、日本の地点では祝日名も表示
- **現在の天気と今日の詳細**：気温・天気・最高／最低気温・降水確率・湿度・風速
- **明日の天気**：日中の様子を主にしつつ、「夜遅く霧雨」のように時間帯の注記つきで表示
- **3時間ごとの予報**：今日と明日の8枠ずつ
- **これから雨の予報**：まもなく雨・雪・雷が始まるときは帯でお知らせ
- **週間予報**：7日分を下部に表示
- **2地点表示**：住んでいる場所（第1地点）と、気にしている場所（第2地点）を同時表示。第2地点の現地時刻も出ます。右端のボックスをタップすると、大きく表示する地点を切り替えられます（設定自体は入れ替わりません。時計のタイムゾーンは表示中の地点に追随します）
- **地点の選択**：日本の全1,739市区町村（都道府県から探せます）と、世界の12,467都市から選べます。海外の都市を選ぶと現地時間（サマータイム対応）で表示
- **日英UI**：設定画面で日本語／English を切り替え可能
- **本体で完結する設定**：Wi-Fi・地点・言語はすべて本体のタッチ画面から設定でき、microSD カード（`/tab5-weather/config.json`）に保存されます
- 天気データは Open-Meteo（APIキー不要）から10分ごとに取得。取得は裏側で行うので、秒表示やタッチが止まることはありません

## 必要なもの

- M5Stack Tab5
- microSD カード（設定とキャッシュの保存用）
- 2.4GHz 帯の Wi-Fi

## 書き込み方

### M5Burner を使う場合

M5Burner で「Tab5 Weather Clock」と検索して書き込めます。

### ソースからビルドする場合（PlatformIO）

1. VS Code + PlatformIO でこのフォルダを開きます（プロジェクトの新規作成は不要です。フォルダを開くだけで認識されます）
2. 初期設定を変えたい場合だけ、`include/config.h.example` を `include/config.h` という名前でコピーし、Wi-Fi と地点を自分の値に書き換えます。通常は不要で、書き込み後に本体の設定画面で入れるほうが簡単です
3. Tab5 をデータ通信できる USB-C ケーブルで PC につなぎます（書き込みに失敗するときは、電源ボタン長押しでダウンロードモードにしてから再試行）
4. VS Code 下部の ✓（Build）でビルド、→（Upload）で書き込みます。コマンドラインなら `pio run` / `pio run -t upload`
5. 初回ビルドだけはプラットフォームとライブラリのダウンロードで数分〜十数分かかります。2回目以降は差分だけなので速くなります

ビルド成果物の `.pio/build/m5stack-tab5/firmware.bin` は、M5Stack Launcher から SD カード経由で起動することもできます。

## 使い方

- 初回起動で Wi-Fi につながらない場合は設定画面が自動で開くので、SSID を選んでパスワードを入れてください
- 右上の歯車アイコンから設定画面を開けます：Wi-Fi 設定／第1地点／第2地点／2地点表示のオン・オフ／言語
- 地点は「日本の主要都市」「都道府県から探す」「海外の都市」から選べます
- 2回目以降の電源ONでは、前回の天気がすぐ表示され、少しして最新の天気に切り替わります

## フォルダ構成

```
tab5-weather-clock/
  platformio.ini       ← ボード・ライブラリ等の設定
  include/
    config.h.example   ← 設定の見本（使うときは config.h にコピー）
    cities_jp.h        ← 全国1,739市区町村の名前＋座標（自動生成）
    cities_world.h     ← 世界12,467都市の名前＋座標＋タイムゾーン（自動生成）
    font_vlw.h         ← 時計・気温用の VLW フォントデータ（自動生成）
    font_vlw_ui.h      ← 設定画面用の VLW フォントデータ（自動生成）
  src/
    main.cpp           ← 本体のプログラム
  tools/
    gen_cities.py / gen_cities_world.py / gen_vlw.py / gen_vlw_ui.py
                       ← 上記ヘッダの生成スクリプト
  SPEC.md              ← 画面仕様と設計判断の記録
```

## うまくいかないとき

| 症状 | 確認すること |
|---|---|
| `Failed to install Python dependencies into penv`（exit code: 2） | pioarduino 55系の初回セットアップでよくある途中失敗。①何も消さずにそのままもう一度ビルド（2回目で続きが入って進むことが多い）②2回目も同じなら VS Code を閉じて `.platformio/platforms/espressif32` と `.platformio/packages/tool-esp_install` を削除して開き直し、再ビルド。③それでも同じなら PlatformIO ターミナルで `pio run -v` を実行し、止まった直前の行を見る。時間を置いての再試行も有効。platformio.ini の版数（55.03.35）を安易に上げないこと |
| 画面が真っ白／真っ黒 | platformio.ini は M5Unified ^0.2.17 / M5GFX ^0.2.22 に固定済み。まず `.pio` フォルダを消して再ビルド |
| Wi-Fi 接続失敗で止まる | SSID / パスワードの typo、2.4GHz 帯かどうか |
| Upload でポートが見つからない | ケーブルが充電専用でないか、ダウンロードモードに入れたか、別のアプリがポートを掴んでいないか |
| ビルドエラーが大量に出る | まず `.pio` フォルダを削除して `pio run` し直す |
| `command 'platformio-ide.build' not found` | VS Code 側の問題。①このフォルダ自体を開いているか ②拡張機能で PlatformIO IDE が有効か ③コマンドパレットで `Developer: Reload Window` を実行し、初回セットアップ完了まで数分待つ ④ターミナルで `pio run` と打ってもビルドできる |
| `The program size ... is greater than maximum allowed (1310720 bytes)` | パーティション表の設定不足。platformio.ini に `board_build.partitions = default_16MB.csv` が必要（本リポジトリには設定済み） |
| `unrecognized command-line option '-mlongcalls'` | プラットフォームとライブラリのバージョン不整合。本リポジトリの platformio.ini（pioarduino 55.03.35 ＋ M5Unified/M5GFX 0.2.x 系）を使い、`.pio` を削除して再ビルド |

## 注意

- 本物の `config.h`（Wi-Fi パスワードを入れた場合）は公開しないでください。リポジトリに置くのは見本の `config.h.example` だけで、`config.h` は `.gitignore` で除外しています。
- 天気取得の HTTPS は証明書検証を簡易化しています（main.cpp 内にコメントあり）。

## ライセンスとクレジット

- 本ソフトウェア（コード）は MIT License です。本文はリポジトリ直下の `LICENSE` を参照してください。
- フォント：`include/font_vlw.h` / `include/font_vlw_ui.h` の字形データは Noto Sans CJK JP（Copyright 2014-2021 Adobe）から抽出したもので、SIL Open Font License 1.1 のもとで配布されます。全文は `LICENSE-NotoSansCJK.txt` を参照してください。
- 日本の地名データ（`include/cities_jp.h`）：Geolonia 住所データ（CC BY 4.0）。元データは国土交通省「位置参照情報」。
- 世界の地名データ（`include/cities_world.h`）：GeoNames（CC BY 4.0、https://www.geonames.org/）。
- 天気データ：Open-Meteo（https://open-meteo.com/）。
