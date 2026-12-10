// ============================================================
// Tab5 Weather Clock v0.43.1
// M5Stack Tab5 用の天気時計 (NTP 時計 + Open-Meteo / APIキー不要)
//
// 2地点表示・日本の祝日表示・日英UI に対応。設定は本体の画面で
// 完結し、microSD の /tab5-weather/config.json に保存される。
// 画面仕様と設計判断、バージョン履歴は SPEC.md に集約している
// (このファイルの冒頭には履歴を残さない方針)。
// 使い方とビルド手順は README.md を参照。
// ============================================================
#include <Arduino.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <SD_MMC.h>
#include <time.h>
#include <sys/time.h>
#include <string.h>
#include <stdarg.h>

#include "config.h"
#include "cities_jp.h"     // 全国市区町村データ (自動生成)
#include "cities_world.h"  // 世界の都市データ (自動生成)
#include "font_vlw.h"      // 滑らかな数字フォント (自動生成)
#include "font_vlw_ui.h"   // 設定画面用 VLW フォント 36px (自動生成)

// 画面保存ボタンを設定メニューに出すか (機能自体は残し、表示だけ切る。
// 公開版の既定は false。スクリーンショットを撮りたいときだけ true にする)
const bool CAPTURE_BUTTON = false;

// ---- Tab5 のピン (Wi-Fi用 ESP32-C6 への SDIO) ----
#define SDIO2_CLK GPIO_NUM_12
#define SDIO2_CMD GPIO_NUM_13
#define SDIO2_D0  GPIO_NUM_11
#define SDIO2_D1  GPIO_NUM_10
#define SDIO2_D2  GPIO_NUM_9
#define SDIO2_D3  GPIO_NUM_8
#define SDIO2_RST GPIO_NUM_15

// ---- Tab5 のピン (microSD スロット, SDIO 4bit / SDMMC slot 0) ----
// 公式 PinMap: DAT0=39, DAT1=40, DAT2=41, DAT3=42, CLK=43, CMD=44
#define SD_D0  GPIO_NUM_39
#define SD_D1  GPIO_NUM_40
#define SD_D2  GPIO_NUM_41
#define SD_D3  GPIO_NUM_42
#define SD_CLK GPIO_NUM_43
#define SD_CMD GPIO_NUM_44

#define SETTINGS_DIR  "/tab5-weather"
#define SETTINGS_PATH "/tab5-weather/config.json"
#define SETTINGS_TMP  "/tab5-weather/config.tmp"
#define CACHE_PATH    "/tab5-weather/cache.json"
#define CACHE_TMP     "/tab5-weather/cache.tmp"
#define SETTINGS_APP  "tab5-weather"
#define SETTINGS_VERSION 1

// ============================================================
// 画面の文言テーブル (国際化の土台)。項目を追加するときは
// 構造体の末尾に足し、日英両方に値を入れること。
// ============================================================
struct UiStrings {
  const char* settings;      // 1
  const char* wifi;          // 2
  const char* city;          // 3
  const char* back;          // 4
  const char* wifiList;      // 5
  const char* scanning;      // 6
  const char* noNetwork;     // 7
  const char* rescan;        // 8
  const char* manualSsid;    // 9
  const char* ssidInput;     // 10
  const char* passwordInput; // 11
  const char* connecting;    // 12
  const char* connected;     // 13
  const char* connectFailed; // 14
  const char* checkPassword; // 15
  const char* saved;         // 16
  const char* sdMissing;     // 17
  const char* showPass;      // 18
  const char* hidePass;      // 19
  const char* kbSymbols;     // 20
  const char* kbAbc;         // 21
  const char* del;           // 22
  const char* cancel;        // 23
  const char* ok;            // 24
  const char* space;         // 25
  const char* notConnected;  // 26
  const char* needWifi;      // 27
  const char* timeNotSynced; // 28
  const char* humidity;      // 29
  const char* wind;          // 30
  const char* high;          // 31
  const char* low;           // 32
  const char* fetching;      // 33
  const char* selectCity;    // 34
  const char* locked;        // 35
  const char* shift;         // 36
  const char* tomorrow;      // 37
  const char* today;         // 38
  const char* precip;        // 39
  const char* cachedLabel;   // 40
  const char* majorCities;   // 41
  const char* byPrefecture;  // 42
  const char* worldCities;   // 43
  const char* selectPrefecture; // 44
  const char* selectCountry; // 45
  const char* language;      // 46
  const char* hideInfo;      // 47
  const char* showInfo;      // 48
  const char* capture;       // 49
  const char* loading;       // 50
  const char* firstPlace;    // 51
  const char* dualMode;      // 52
  const char* secondPlace;   // 53
  const char* notSet;        // 54
  const char* on;            // 55
  const char* off;           // 56
  const char* qualEarly;     // 57 明け方 / in the early morning
  const char* qualNight;     // 58 夜 / at night
  const char* qualLate;      // 59 夜遅く / late at night
};

const UiStrings STR_JA = {
  "設定", "Wi-Fi設定", "都市設定", "戻る",
  "Wi-Fi一覧", "スキャン中...", "見つかりませんでした", "再スキャン", "SSID直接入力",
  "SSIDを入力", "パスワードを入力", "接続中...", "接続しました", "接続できませんでした",
  "パスワードを確認してください", "保存しました", "SDなし：設定を保存できません",
  "表示", "隠す", "記号", "ABC", "消す", "取消", "決定", "スペース",
  "未接続", "右上の歯車からWi-Fiを設定してください", "時刻が未取得です",
  "湿度", "風", "最高", "最低", "天気を取得中...", "都市を選択", "[鍵]", "Shift",
  "明日", "今日", "降水確率", "前回データ",
  "主要都市", "都道府県から探す", "海外の都市", "都道府県を選択", "国を選択",
  "言語", "非表示", "接続情報を表示", "画面保存", "読み込み中…",
  "第1地点", "2地点表示", "第2地点", "未設定", "オン", "オフ",
  "明け方", "夜", "夜遅く",
};

const UiStrings STR_EN = {
  "Settings", "Wi-Fi", "City", "Back",
  "Wi-Fi Networks", "Scanning...", "No networks found", "Rescan", "Enter SSID",
  "Enter SSID", "Enter Password", "Connecting...", "Connected", "Connection failed",
  "Please check the password", "Saved", "No SD card: cannot save settings",
  "Show", "Hide", "#+=", "ABC", "Del", "Cancel", "OK", "Space",
  "Not connected", "Set up Wi-Fi from the gear icon (top right)", "Time not synced",
  "Humidity", "Wind", "High", "Low", "Fetching weather...", "Select a city", "[locked]", "Shift",
  "Tomorrow", "Today", "Precip.", "Cached",
  "Major cities (Japan)", "By prefecture (Japan)", "World cities",
  "Select a prefecture", "Select a country",
  "Language", "Hide", "Show connection info", "Capture", "Loading...",
  "First place", "Dual display", "Second place", "Not set", "On", "Off",
  "in the early morning", "at night", "late at night",
};

const UiStrings* ui = &STR_JA;
bool langEn = false;
// applyLang() は Settings 定義のあと (設定セクション) で定義する

// ============================================================
// 都市プリセット (日本)。名前は日英両方を持つ。
// 並びは都道府県順 (北→南)、後半に主要都市を追加。
// ============================================================
struct City {
  const char* ja;
  const char* en;
  float lat;
  float lon;
};

const City CITIES[] = {
  {"札幌",   "Sapporo",   43.0621, 141.3544},
  {"青森",   "Aomori",    40.8246, 140.7400},
  {"盛岡",   "Morioka",   39.7036, 141.1527},
  {"仙台",   "Sendai",    38.2682, 140.8694},
  {"秋田",   "Akita",     39.7186, 140.1024},
  {"山形",   "Yamagata",  38.2404, 140.3633},
  {"福島",   "Fukushima", 37.7608, 140.4748},
  {"水戸",   "Mito",      36.3418, 140.4468},
  {"宇都宮", "Utsunomiya",36.5551, 139.8829},
  {"前橋",   "Maebashi",  36.3895, 139.0634},
  {"さいたま","Saitama",  35.8617, 139.6455},
  {"千葉",   "Chiba",     35.6074, 140.1065},
  {"東京",   "Tokyo",     35.6812, 139.7671},
  {"横浜",   "Yokohama",  35.4437, 139.6380},
  {"新潟",   "Niigata",   37.9162, 139.0364},
  {"富山",   "Toyama",    36.6953, 137.2113},
  {"金沢",   "Kanazawa",  36.5613, 136.6562},
  {"福井",   "Fukui",     36.0652, 136.2216},
  {"甲府",   "Kofu",      35.6642, 138.5684},
  {"長野",   "Nagano",    36.6513, 138.1810},
  {"岐阜",   "Gifu",      35.4233, 136.7606},
  {"静岡",   "Shizuoka",  34.9756, 138.3828},
  {"名古屋", "Nagoya",    35.1815, 136.9066},
  {"津",     "Tsu",       34.7303, 136.5086},
  {"大津",   "Otsu",      35.0045, 135.8686},
  {"京都",   "Kyoto",     35.0116, 135.7681},
  {"大阪",   "Osaka",     34.7024, 135.4959},
  {"神戸",   "Kobe",      34.6901, 135.1956},
  {"奈良",   "Nara",      34.6851, 135.8049},
  {"和歌山", "Wakayama",  34.2260, 135.1675},
  {"鳥取",   "Tottori",   35.5011, 134.2351},
  {"松江",   "Matsue",    35.4723, 133.0505},
  {"岡山",   "Okayama",   34.6618, 133.9351},
  {"広島",   "Hiroshima", 34.3853, 132.4553},
  {"山口",   "Yamaguchi", 34.1858, 131.4712},
  {"徳島",   "Tokushima", 34.0658, 134.5593},
  {"高松",   "Takamatsu", 34.3401, 134.0434},
  {"松山",   "Matsuyama", 33.8392, 132.7657},
  {"高知",   "Kochi",     33.5486, 133.5497},
  {"福岡",   "Fukuoka",   33.5897, 130.4207},
  {"佐賀",   "Saga",      33.2492, 130.2988},
  {"長崎",   "Nagasaki",  32.7503, 129.8779},
  {"熊本",   "Kumamoto",  32.7898, 130.7417},
  {"大分",   "Oita",      33.2382, 131.6126},
  {"宮崎",   "Miyazaki",  31.9111, 131.4202},
  {"鹿児島", "Kagoshima", 31.5602, 130.5581},
  {"那覇",   "Naha",      26.2124, 127.6809},
  // 主要都市の追加
  {"旭川",   "Asahikawa", 43.7707, 142.3650},
  {"函館",   "Hakodate",  41.7687, 140.7288},
  {"郡山",   "Koriyama",  37.4003, 140.3597},
  {"つくば", "Tsukuba",   36.0835, 140.0764},
  {"高崎",   "Takasaki",  36.3219, 139.0033},
  {"八王子", "Hachioji",  35.6662, 139.3160},
  {"川崎",   "Kawasaki",  35.5308, 139.7029},
  {"相模原", "Sagamihara",35.5715, 139.3730},
  {"船橋",   "Funabashi", 35.6947, 139.9826},
  {"松本",   "Matsumoto", 36.2380, 137.9715},
  {"浜松",   "Hamamatsu", 34.7108, 137.7261},
  {"豊田",   "Toyota",    35.0824, 137.1563},
  {"姫路",   "Himeji",    34.8152, 134.6856},
  {"堺",     "Sakai",     34.5733, 135.4830},
  {"北九州", "Kitakyushu",33.8834, 130.8731},
};
const int CITY_COUNT = sizeof(CITIES) / sizeof(CITIES[0]);

const char* cityName(const City& c) { return langEn ? c.en : c.ja; }

// ============================================================
// 設定 (アプリ専用層は SD、Wi-Fi は NVS 共有が正で SD は予備)
// ============================================================
struct Settings {
  char ssid[33] = "";
  char password[65] = "";
  char placeName[64] = "";
  float lat = 0;
  float lon = 0;
  char tz[64] = "JST-9";  // 地点の POSIX タイムゾーン (サマータイム規則を含む)
  char lang[8] = "ja";
  // 第2地点 (2地点表示用)
  char place2Name[64] = "";
  float lat2 = 0;
  float lon2 = 0;
  char tz2[64] = "JST-9";
  bool dual = false;  // 2地点表示が有効か
};
Settings settings;
bool sdReady = false;        // SD がマウントできたか
bool wifiCredsKnown = false; // settings.ssid/password に中身があるか
bool ntpConfigured = false;

void applyLang() {
  langEn = (strcmp(settings.lang, "en") == 0);
  ui = langEn ? &STR_EN : &STR_JA;
}

void loadDefaults() {
  strncpy(settings.placeName, WEATHER_PLACE_NAME, sizeof(settings.placeName) - 1);
  settings.lat = WEATHER_LATITUDE;
  settings.lon = WEATHER_LONGITUDE;
  strncpy(settings.tz, "JST-9", sizeof(settings.tz) - 1);
  strncpy(settings.lang, "ja", sizeof(settings.lang) - 1);
  settings.place2Name[0] = '\0';
  settings.lat2 = 0;
  settings.lon2 = 0;
  strncpy(settings.tz2, "JST-9", sizeof(settings.tz2) - 1);
  settings.dual = false;
  settings.ssid[0] = '\0';
  settings.password[0] = '\0';
  wifiCredsKnown = false;
}

// config.h に実物の Wi-Fi 設定が書かれているか (プレースホルダでないか)
bool configHasWifi() {
  return WIFI_SSID[0] != '\0' && strcmp(WIFI_SSID, "YOUR_WIFI_SSID") != 0;
}

bool initSD() {
  SD_MMC.setPins(SD_CLK, SD_CMD, SD_D0, SD_D1, SD_D2, SD_D3);
  sdReady = SD_MMC.begin("/sdcard", false, false, 20000);
  Serial.printf("SD: %s\n", sdReady ? "マウントOK" : "なし/失敗");
  return sdReady;
}

bool loadSdSettings() {
  if (!sdReady) return false;
  File f = SD_MMC.open(SETTINGS_PATH, FILE_READ);
  if (!f) {
    Serial.println("SD設定: ファイルなし");
    return false;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    Serial.printf("SD設定: 解析失敗 %s\n", err.c_str());
    return false;
  }
  const char* app = doc["app"] | "";
  int ver = doc["version"] | 0;
  if (strcmp(app, SETTINGS_APP) != 0 || ver != SETTINGS_VERSION) {
    Serial.printf("SD設定: 名札不一致 (app=%s version=%d) のため使わない\n", app, ver);
    return false;
  }
  const char* s = doc["wifi"]["ssid"] | "";
  if (s[0] != '\0') {
    strncpy(settings.ssid, s, sizeof(settings.ssid) - 1);
    strncpy(settings.password, doc["wifi"]["password"] | "", sizeof(settings.password) - 1);
    wifiCredsKnown = true;
  }
  const char* pn = doc["place"]["name"] | "";
  if (pn[0] != '\0') {
    strncpy(settings.placeName, pn, sizeof(settings.placeName) - 1);
    settings.lat = doc["place"]["lat"] | settings.lat;
    settings.lon = doc["place"]["lon"] | settings.lon;
    const char* tzv = doc["place"]["tz"] | "";
    if (tzv[0] != '\0') strncpy(settings.tz, tzv, sizeof(settings.tz) - 1);
  }
  const char* lg = doc["lang"] | "";
  if (lg[0] != '\0') strncpy(settings.lang, lg, sizeof(settings.lang) - 1);
  const char* p2 = doc["place2"]["name"] | "";
  if (p2[0] != '\0') {
    strncpy(settings.place2Name, p2, sizeof(settings.place2Name) - 1);
    settings.lat2 = doc["place2"]["lat"] | 0.0f;
    settings.lon2 = doc["place2"]["lon"] | 0.0f;
    const char* tz2v = doc["place2"]["tz"] | "";
    if (tz2v[0] != '\0') strncpy(settings.tz2, tz2v, sizeof(settings.tz2) - 1);
  }
  settings.dual = doc["dual"] | false;
  Serial.println("SD設定: 読み込みOK");
  return true;
}

bool saveSdSettings() {
  if (!sdReady) {
    Serial.println("SD設定: SDがないため保存できない");
    return false;
  }
  if (!SD_MMC.exists(SETTINGS_DIR)) SD_MMC.mkdir(SETTINGS_DIR);

  JsonDocument doc;
  doc["app"] = SETTINGS_APP;
  doc["version"] = SETTINGS_VERSION;
  doc["lang"] = settings.lang;
  if (wifiCredsKnown) {
    doc["wifi"]["ssid"] = settings.ssid;
    doc["wifi"]["password"] = settings.password;
  }
  doc["place"]["name"] = settings.placeName;
  doc["place"]["lat"] = settings.lat;
  doc["place"]["lon"] = settings.lon;
  doc["place"]["tz"] = settings.tz;
  doc["dual"] = settings.dual;
  if (settings.place2Name[0] != '\0') {
    doc["place2"]["name"] = settings.place2Name;
    doc["place2"]["lat"] = settings.lat2;
    doc["place2"]["lon"] = settings.lon2;
    doc["place2"]["tz"] = settings.tz2;
  }

  // 書き込み途中の電源断で壊れないよう、一時ファイルに書いてから差し替える
  File f = SD_MMC.open(SETTINGS_TMP, FILE_WRITE);
  if (!f) return false;
  serializeJson(doc, f);
  f.close();
  SD_MMC.remove(SETTINGS_PATH);
  bool ok = SD_MMC.rename(SETTINGS_TMP, SETTINGS_PATH);
  Serial.printf("SD設定: 保存 %s\n", ok ? "OK" : "失敗");
  return ok;
}

// ============================================================
// 天気
// ============================================================
struct Weather {
  float temp = NAN;
  float maxTemp = NAN;
  float minTemp = NAN;
  int humidity = -1;
  float wind = NAN;
  int code = -1;
  bool ok = false;
} weather;

// 予報データ (明日・週間・3時間ごと)
struct Forecast {
  int todayCode = -1;
  int tomorrowCode = -1;
  int tomorrowDayCode = -1;  // 明日の日中 (6-17時) の最頻コード
  int tomorrowQual = 0;      // 時間帯注記: 0=なし 1=明け方 2=夜 3=夜遅く
  float tomorrowMax = NAN;
  float tomorrowMin = NAN;
  int todayPop = -1;     // 今日の降水確率 (日最大、-1 は不明)
  int tomorrowPop = -1;
  int weekCode[7];
  float weekMax[7];
  float weekMin[7];
  int weekWday[7];       // 0=日曜
  bool weekOk = false;
  struct Slot {
    int hour = 0;
    float temp = NAN;
    int code = -1;
    int pop = -1;
  };
  Slot slots[16];  // 今日8 + 明日8 (0/3/…/21時固定)
  int slotCount = 0;
  bool slotsOk = false;
} fc;

// 第2地点の天気データ (2地点表示用)
Weather weather2;
Forecast fc2;

// 2地点表示が実際に有効か (オン + 第2地点が選ばれている)
bool dualActive() {
  return settings.dual && settings.place2Name[0] != '\0';
}

// 表示フォーカス: true の間は第2地点を大きく表示する。表示だけの
// 状態で、設定は変えず保存もしない (再起動すると第1地点に戻る)
bool focusSecond = false;

// 大きく表示している地点の TZ (時計と祝日判定はこちらに追随する)
const char* focusTz() {
  return (focusSecond && dualActive()) ? settings.tz2 : settings.tz;
}

// 年月日から曜日 (0=日曜) を計算する (Sakamoto の方法)
int weekdayOf(int y, int m, int d) {
  static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) y -= 1;
  return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

const char* WD_JA[7] = {"日", "月", "火", "水", "木", "金", "土"};
const char* WD_EN[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

// ============================================================
// 日本の祝日 (2020年以降の祝日法ベースで計算する。通信は不要)
// 名前は日英ペア。振替休日・国民の休日もここで求める。
// ============================================================
enum {
  HOL_NEWYEAR, HOL_COMING_OF_AGE, HOL_FOUNDATION, HOL_EMPEROR,
  HOL_VERNAL, HOL_SHOWA, HOL_CONSTITUTION, HOL_GREENERY, HOL_CHILDREN,
  HOL_MARINE, HOL_MOUNTAIN, HOL_AGED, HOL_AUTUMNAL, HOL_SPORTS,
  HOL_CULTURE, HOL_LABOR, HOL_SUBSTITUTE, HOL_CITIZENS, HOL_COUNT
};
const char* HOL_JA[HOL_COUNT] = {
  "元日", "成人の日", "建国記念の日", "天皇誕生日", "春分の日",
  "昭和の日", "憲法記念日", "みどりの日", "こどもの日", "海の日",
  "山の日", "敬老の日", "秋分の日", "スポーツの日", "文化の日",
  "勤労感謝の日", "振替休日", "国民の休日"
};
const char* HOL_EN[HOL_COUNT] = {
  "New Year's Day", "Coming of Age Day", "National Foundation Day",
  "Emperor's Birthday", "Vernal Equinox Day", "Showa Day",
  "Constitution Memorial Day", "Greenery Day", "Children's Day",
  "Marine Day", "Mountain Day", "Respect for the Aged Day",
  "Autumnal Equinox Day", "Sports Day", "Culture Day",
  "Labor Thanksgiving Day", "Substitute Holiday", "Citizens' Holiday"
};

// その年の祝日を (月, 日, 名前index) のリストにする。戻り値は件数。
int buildHolidayList(int year, int* months, int* days, int* names) {
  int n = 0;
  auto add = [&](int m, int d, int idx) {
    months[n] = m; days[n] = d; names[n] = idx; n++;
  };
  // 春分・秋分の日 (1980〜2099 の近似式)
  int y80 = year - 1980;
  int vernal = (int)(20.8431 + 0.242194 * y80) - y80 / 4;
  int autumnal = (int)(23.2488 + 0.242194 * y80) - y80 / 4;
  // 第n月曜を求める
  auto nthMonday = [&](int m, int nth) {
    int wd1 = weekdayOf(year, m, 1);          // 1日の曜日 (0=日曜)
    int first = 1 + ((1 - wd1 + 7) % 7);      // 最初の月曜
    return first + 7 * (nth - 1);
  };
  add(1, 1, HOL_NEWYEAR);
  add(1, nthMonday(1, 2), HOL_COMING_OF_AGE);
  add(2, 11, HOL_FOUNDATION);
  add(2, 23, HOL_EMPEROR);
  add(3, vernal, HOL_VERNAL);
  add(4, 29, HOL_SHOWA);
  add(5, 3, HOL_CONSTITUTION);
  add(5, 4, HOL_GREENERY);
  add(5, 5, HOL_CHILDREN);
  add(7, nthMonday(7, 3), HOL_MARINE);
  add(8, 11, HOL_MOUNTAIN);
  add(9, nthMonday(9, 3), HOL_AGED);
  add(9, autumnal, HOL_AUTUMNAL);
  add(10, nthMonday(10, 2), HOL_SPORTS);
  add(11, 3, HOL_CULTURE);
  add(11, 23, HOL_LABOR);
  int base = n;
  // 日付順に並べ替える (振替・国民の判定を簡単にするため)
  for (int i = 0; i + 1 < n; i++) {
    for (int j = i + 1; j < n; j++) {
      if (months[j] < months[i] || (months[j] == months[i] && days[j] < days[i])) {
        int t;
        t = months[i]; months[i] = months[j]; months[j] = t;
        t = days[i]; days[i] = days[j]; days[j] = t;
        t = names[i]; names[i] = names[j]; names[j] = t;
      }
    }
  }
  auto isHoliday = [&](int m, int d) {
    for (int i = 0; i < n; i++) if (months[i] == m && days[i] == d) return true;
    return false;
  };
  // 振替休日: 祝日が日曜なら、翌日以降の最初の平日 (祝日でない日)
  for (int i = 0; i < base; i++) {
    if (weekdayOf(year, months[i], days[i]) != 0) continue;
    int m = months[i], d = days[i];
    do { d++; } while (isHoliday(m, d));
    add(m, d, HOL_SUBSTITUTE);
  }
  // 国民の休日: 祝日に挟まれた平日 (前日と翌日がどちらも祝日)
  // 5月と9月にしか現れないので、その範囲だけ探す
  const int scanM[2] = {5, 9};
  for (int s = 0; s < 2; s++) {
    int m = scanM[s];
    for (int d = 2; d <= 30; d++) {
      int wd = weekdayOf(year, m, d);
      if (wd == 0 || wd == 6) continue;
      if (!isHoliday(m, d) && isHoliday(m, d - 1) && isHoliday(m, d + 1)) {
        add(m, d, HOL_CITIZENS);
      }
    }
  }
  return n;
}

// 指定日が祝日なら名前 index、違えば -1
int holidayIndex(int year, int m, int d) {
  static int cacheYear = -1;
  static int months[24], days[24], names[24];
  static int count = 0;
  if (year != cacheYear) {
    count = buildHolidayList(year, months, days, names);
    cacheYear = year;
  }
  for (int i = 0; i < count; i++) {
    if (months[i] == m && days[i] == d) return names[i];
  }
  return -1;
}

// 地点が日本か (国内の市区町村も、世界都市から選んだ日本の都市も
// TZ は "JST-9" になる。韓国は "KST-9" で別文字列)
bool placeIsJapan() {
  return strcmp(focusTz(), "JST-9") == 0;
}

unsigned long lastWeatherFetch = 0;
int lastDrawnMinute = -1;
int lastDrawnSecond = -1;
int secX = 344, secY = 164;  // 秒の描画位置 (drawScreen が実測して決める)
bool secSmooth = false;      // 秒を VLW フォントで描いているか
bool menuInfoShown = false;  // 設定の接続情報を表示中か (既定は非表示。通常画面で解除)
int infoBtnX = -1;           // 接続情報ボタンの x (drawMenu が決める)
int infoBtnW = 0;            // 接続情報ボタンの幅 (表示状態で変わる)
char lastWeatherError[64] = "";

void setWeatherError(const char* fmt, ...) {
  char buf[64];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  strncpy(lastWeatherError, buf, sizeof(lastWeatherError) - 1);
  lastWeatherError[sizeof(lastWeatherError) - 1] = '\0';
  Serial.printf("天気取得失敗: %s\n", lastWeatherError);
}

// Open-Meteo の天気コード (WMO) を表示言語の言葉にする
const char* weatherText(int code) {
  if (langEn) {
    switch (code) {
      case 0:           return "Clear";
      case 1:           return "Mostly clear";
      case 2:           return "Partly cloudy";
      case 3:           return "Cloudy";
      case 45: case 48: return "Fog";
      case 51: case 53: case 55: return "Drizzle";
      case 56: case 57: return "Freezing drizzle";
      case 61:          return "Light rain";
      case 63:          return "Rain";
      case 65:          return "Heavy rain";
      case 66: case 67: return "Freezing rain";
      case 71:          return "Light snow";
      case 73:          return "Snow";
      case 75:          return "Heavy snow";
      case 77:          return "Snow grains";
      case 80:          return "Light showers";
      case 81:          return "Showers";
      case 82:          return "Violent showers";
      case 85: case 86: return "Snow showers";
      case 95:          return "Thunderstorm";
      case 96: case 99: return "Thunderstorm, hail";
      default:          return "Unknown";
    }
  }
  switch (code) {
    case 0:           return "快晴";
    case 1:           return "晴れ";
    case 2:           return "晴れ時々曇り";
    case 3:           return "曇り";
    case 45: case 48: return "霧";
    case 51: case 53: case 55: return "霧雨";
    case 56: case 57: return "着氷性の霧雨";
    case 61:          return "小雨";
    case 63:          return "雨";
    case 65:          return "大雨";
    case 66: case 67: return "着氷性の雨";
    case 71:          return "小雪";
    case 73:          return "雪";
    case 75:          return "大雪";
    case 77:          return "霧雪";
    case 80:          return "にわか雨 (弱)";
    case 81:          return "にわか雨";
    case 82:          return "にわか雨 (強)";
    case 85: case 86: return "にわか雪";
    case 95:          return "雷雨";
    case 96: case 99: return "雷雨 (ひょう)";
    default:          return "不明";
  }
}

// ============================================================
// 起動高速化: RTC と天気キャッシュ
// ============================================================
bool showingCache = false;   // 前回キャッシュを表示中か
time_t cacheFetchedAt = 0;   // キャッシュの取得時刻
bool mainShown = false;      // 通常画面を既に表示したか (起動時ステータス抑制用)

// RTC (RX8130CE) の時刻をシステム時計にセットする。成功で true。
bool applyRtcTime() {
  if (!M5.Rtc.isEnabled()) return false;
  auto dt = M5.Rtc.getDateTime();
  if (dt.date.year < 2025 || dt.date.year > 2030) return false;
  struct tm tmv = {};
  tmv.tm_year = dt.date.year - 1900;
  tmv.tm_mon = dt.date.month - 1;
  tmv.tm_mday = dt.date.date;
  tmv.tm_hour = dt.time.hours;
  tmv.tm_min = dt.time.minutes;
  tmv.tm_sec = dt.time.seconds;
  tmv.tm_isdst = 0;
  setenv("TZ", settings.tz, 1);
  tzset();
  time_t epoch = mktime(&tmv);
  if (epoch <= 0) return false;
  struct timeval tv;
  tv.tv_sec = epoch;
  tv.tv_usec = 0;
  settimeofday(&tv, nullptr);
  Serial.printf("RTCから時刻を設定: %04d/%02d/%02d %02d:%02d:%02d\n",
                dt.date.year, dt.date.month, dt.date.date,
                dt.time.hours, dt.time.minutes, dt.time.seconds);
  return true;
}

// システム時計 (NTP同期後) を RTC に書き戻す
void syncRtcFromSystem() {
  if (!M5.Rtc.isEnabled()) return;
  time_t now = time(nullptr);
  struct tm lt;
  localtime_r(&now, &lt);
  if (lt.tm_year + 1900 < 2026) return;  // 未同期らしい時刻は書かない
  M5.Rtc.setDateTime(&lt);
}

// 取得できた天気を SD にキャッシュする (次回起動時の即時表示用)
void saveWeatherCache() {
  if (!sdReady || !weather.ok) return;
  if (!SD_MMC.exists(SETTINGS_DIR)) SD_MMC.mkdir(SETTINGS_DIR);
  JsonDocument doc;
  doc["app"] = SETTINGS_APP;
  doc["fetchedAt"] = (long long)time(nullptr);
  doc["lat"] = settings.lat;
  doc["lon"] = settings.lon;
  auto writePlace = [&](const char* wKey, const char* fKey, const Weather& W, const Forecast& F) {
    JsonObject w = doc[wKey].to<JsonObject>();
    w["temp"] = W.temp;
    w["max"] = W.maxTemp;
    w["min"] = W.minTemp;
    w["hum"] = W.humidity;
    w["wind"] = W.wind;
    w["code"] = W.code;
    JsonObject f = doc[fKey].to<JsonObject>();
    f["todayCode"] = F.todayCode;
    f["todayPop"] = F.todayPop;
    f["tomCode"] = F.tomorrowCode;
    f["tomDay"] = F.tomorrowDayCode;
    f["tomQual"] = F.tomorrowQual;
    f["tomMax"] = F.tomorrowMax;
    f["tomMin"] = F.tomorrowMin;
    f["tomPop"] = F.tomorrowPop;
    JsonArray wk = f["week"].to<JsonArray>();
    for (int i = 0; i < 7; i++) {
      JsonArray r = wk.add<JsonArray>();
      r.add(F.weekCode[i]);
      r.add(F.weekMax[i]);
      r.add(F.weekMin[i]);
      r.add(F.weekWday[i]);
    }
    f["grid"] = 2;  // 固定グリッド形式の印 (旧形式のキャッシュと区別)
    JsonArray sl = f["slots"].to<JsonArray>();
    for (int k = 0; k < F.slotCount; k++) {
      JsonArray r = sl.add<JsonArray>();
      r.add(F.slots[k].hour);
      r.add(F.slots[k].temp);
      r.add(F.slots[k].code);
      r.add(F.slots[k].pop);
    }
  };
  writePlace("w", "f", weather, fc);
  if (settings.place2Name[0] != '\0' && weather2.ok) {
    doc["lat2"] = settings.lat2;
    doc["lon2"] = settings.lon2;
    writePlace("w2", "f2", weather2, fc2);
  }
  File file = SD_MMC.open(CACHE_TMP, FILE_WRITE);
  if (!file) return;
  serializeJson(doc, file);
  file.close();
  SD_MMC.remove(CACHE_PATH);
  SD_MMC.rename(CACHE_TMP, CACHE_PATH);
  Serial.println("天気キャッシュ保存 OK");
}

// キャッシュを読み込む。地点が同じで、取得日が今日のときだけ採用する。
bool loadWeatherCache() {
  if (!sdReady) return false;
  File file = SD_MMC.open(CACHE_PATH, FILE_READ);
  if (!file) return false;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, file);
  file.close();
  if (err) return false;
  if (strcmp(doc["app"] | "", SETTINGS_APP) != 0) return false;
  float lat = doc["lat"] | 0.0f, lon = doc["lon"] | 0.0f;
  if (fabsf(lat - settings.lat) > 0.01f || fabsf(lon - settings.lon) > 0.01f) return false;
  time_t fetched = (time_t)(doc["fetchedAt"] | 0LL);
  time_t now = time(nullptr);
  if (fetched <= 0 || now <= 0) return false;
  struct tm ft, nt;
  localtime_r(&fetched, &ft);
  localtime_r(&now, &nt);
  if (ft.tm_year != nt.tm_year || ft.tm_yday != nt.tm_yday) return false;  // 日付が変わったキャッシュは使わない

  auto readPlace = [&](JsonObject wsrc, JsonObject fsrc, Weather& W, Forecast& F) {
    W.temp     = wsrc["temp"] | NAN;
    W.maxTemp  = wsrc["max"] | NAN;
    W.minTemp  = wsrc["min"] | NAN;
    W.humidity = wsrc["hum"] | -1;
    W.wind     = wsrc["wind"] | NAN;
    W.code     = wsrc["code"] | -1;
    F.todayCode    = fsrc["todayCode"] | -1;
    F.todayPop     = fsrc["todayPop"] | -1;
    F.tomorrowCode = fsrc["tomCode"] | -1;
    F.tomorrowDayCode = fsrc["tomDay"] | -1;
    F.tomorrowQual = fsrc["tomQual"] | 0;
    F.tomorrowMax  = fsrc["tomMax"] | NAN;
    F.tomorrowMin  = fsrc["tomMin"] | NAN;
    F.tomorrowPop  = fsrc["tomPop"] | -1;
    F.weekOk = false;
    JsonArray wk = fsrc["week"].as<JsonArray>();
    if (wk.size() >= 7) {
      for (int i = 0; i < 7; i++) {
        F.weekCode[i] = wk[i][0] | -1;
        F.weekMax[i]  = wk[i][1] | NAN;
        F.weekMin[i]  = wk[i][2] | NAN;
        F.weekWday[i] = wk[i][3] | 0;
      }
      F.weekOk = true;
    }
    // 固定グリッド形式 (grid=2) のキャッシュだけコマを採用する
    F.slotCount = 0;
    F.slotsOk = false;
    if ((fsrc["grid"] | 0) == 2) {
      JsonArray sl = fsrc["slots"].as<JsonArray>();
      for (int k = 0; k < 16 && k < (int)sl.size(); k++) {
        F.slots[k].hour = sl[k][0] | 0;
        F.slots[k].temp = sl[k][1] | NAN;
        F.slots[k].code = sl[k][2] | -1;
        F.slots[k].pop  = sl[k][3] | -1;
        F.slotCount++;
      }
      F.slotsOk = F.slotCount > 0;
    }
    W.ok = true;
  };
  readPlace(doc["w"].as<JsonObject>(), doc["f"].as<JsonObject>(), weather, fc);
  // 第2地点分 (保存時の座標が今の第2地点と一致するときだけ採用)
  if (settings.place2Name[0] != '\0' && !doc["w2"].isNull()) {
    float clat2 = doc["lat2"] | 0.0f, clon2 = doc["lon2"] | 0.0f;
    if (fabsf(clat2 - settings.lat2) <= 0.01f && fabsf(clon2 - settings.lon2) <= 0.01f) {
      readPlace(doc["w2"].as<JsonObject>(), doc["f2"].as<JsonObject>(), weather2, fc2);
    }
  }
  showingCache = true;
  cacheFetchedAt = fetched;
  Serial.println("天気キャッシュ読み込み OK");
  return true;
}

// 指定地点の天気を取得して w/f に入れる (裏タスクから呼ぶ)。
// エラー時は errOut に理由を書く。表示用グローバル (weather/fc) や
// キャッシュ保存には触らない (反映はメインループ側で行う)。
bool fetchWeatherFor(float lat, float lon, Weather& w, Forecast& f,
                     char* errOut, size_t errSize) {
  auto failMsg = [&](const char* msg) {
    if (errOut) {
      strncpy(errOut, msg, errSize - 1);
      errOut[errSize - 1] = '\0';
    }
    Serial.printf("天気取得失敗 (%.4f, %.4f): %s\n", lat, lon, msg);
    return false;
  };
  char ebuf[64];
  if (WiFi.status() != WL_CONNECTED) {
    return failMsg("Wi-Fi not connected");
  }

  char url[512];
  snprintf(url, sizeof(url),
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
           "&hourly=temperature_2m,weather_code,precipitation_probability"
           "&forecast_days=7&forecast_hours=48&past_hours=24&timezone=auto",
           lat, lon);
  Serial.printf("天気取得開始: %s\n", url);

  WiFiClientSecure client;
  client.setInsecure();  // スターター版のみ簡易化。本格運用では証明書検証を検討すること
  client.setTimeout(15); // 秒

  HTTPClient http;
  http.setTimeout(15000);  // ミリ秒
  http.useHTTP10(true);    // チャンク転送を避けて JSON のストリーム読みを安定させる
  if (!http.begin(client, url)) {
    return failMsg("HTTP begin failed");
  }
  int status = http.GET();
  if (status != 200) {
    snprintf(ebuf, sizeof(ebuf), "HTTP %d", status);
    http.end();
    return failMsg(ebuf);
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) {
    snprintf(ebuf, sizeof(ebuf), "JSON %s", err.c_str());
    return failMsg(ebuf);
  }

  w.temp     = doc["current"]["temperature_2m"];
  w.humidity = doc["current"]["relative_humidity_2m"];
  w.code     = doc["current"]["weather_code"];
  w.wind     = doc["current"]["wind_speed_10m"];
  w.maxTemp  = doc["daily"]["temperature_2m_max"][0];
  w.minTemp  = doc["daily"]["temperature_2m_min"][0];

  // --- 明日と週間 (daily は7日分) ---
  f.todayCode    = doc["daily"]["weather_code"][0] | -1;
  f.tomorrowCode = doc["daily"]["weather_code"][1] | -1;
  f.tomorrowMax  = doc["daily"]["temperature_2m_max"][1];
  f.tomorrowMin  = doc["daily"]["temperature_2m_min"][1];
  f.todayPop     = doc["daily"]["precipitation_probability_max"][0] | -1;
  f.tomorrowPop  = doc["daily"]["precipitation_probability_max"][1] | -1;
  f.weekOk = false;
  JsonArray dTime = doc["daily"]["time"].as<JsonArray>();
  {
    if (dTime.size() >= 7) {
      for (int i = 0; i < 7; i++) {
        f.weekCode[i] = doc["daily"]["weather_code"][i] | -1;
        f.weekMax[i]  = doc["daily"]["temperature_2m_max"][i];
        f.weekMin[i]  = doc["daily"]["temperature_2m_min"][i];
        int y = 0, m = 0, d = 0;
        const char* ds = dTime[i];
        if (ds && sscanf(ds, "%d-%d-%d", &y, &m, &d) == 3) {
          f.weekWday[i] = weekdayOf(y, m, d);
        } else {
          f.weekWday[i] = i % 7;
        }
      }
      f.weekOk = true;
    }
  }

  // --- 3時間ごと (今日・明日、0/3/…/21時の固定グリッド) ---
  // 日付の照合は daily の日付文字列で行う (地点のタイムゾーンに
  // 依存しないため、第2地点でもそのまま使える)
  f.slotsOk = false;
  f.slotCount = 0;
  {
    JsonArray hTime = doc["hourly"]["time"].as<JsonArray>();
    int hn = (int)hTime.size();
    if (hn > 0 && dTime.size() >= 2) {
      int filled = 0;
      for (int d = 0; d < 2; d++) {
        const char* dateStr = dTime[d];  // "2026-12-02" (地点の現地日付)
        for (int k = 0; k < 8; k++) {
          int wantH = k * 3;
          int found = -1;
          if (dateStr) {
            for (int i = 0; i < hn; i++) {
              const char* ts = hTime[i];
              if (!ts) continue;
              if (strncmp(ts, dateStr, 10) == 0 && atoi(ts + 11) == wantH) {
                found = i;
                break;
              }
            }
          }
          Forecast::Slot& sl = f.slots[d * 8 + k];
          sl.hour = wantH;
          if (found >= 0) {
            sl.temp = doc["hourly"]["temperature_2m"][found];
            sl.code = doc["hourly"]["weather_code"][found] | -1;
            sl.pop  = doc["hourly"]["precipitation_probability"][found] | -1;
            filled++;
          } else {
            sl.temp = NAN;
            sl.code = -1;
            sl.pop = -1;
          }
        }
      }
      f.slotCount = 16;
      f.slotsOk = filled > 0;
    }
  }

  // --- 明日の時間帯注記 (「晴れ 夜遅く霧雨」用) ---
  // daily のコードは「その日で最も目立つ天気」が採用されるため、
  // 日中に出ない天気 (例: 23時だけの霧雨) が明日の天気になることが
  // ある。その場合は日中の代表コードと、daily の天気が現れる
  // 時間帯を求めておき、明日ボックスで併記する
  f.tomorrowDayCode = -1;
  f.tomorrowQual = 0;
  if (f.tomorrowCode >= 0 && dTime.size() >= 2) {
    // iconKindFor と同じ分類を数値で返す (定義が後方のため局所版を使う)
    auto kindOf = [](int c) -> int {
      switch (c) {
        case 0: return 0;
        case 1: case 2: return 1;
        case 3: return 2;
        case 45: case 48: return 3;
        case 71: case 73: case 75: case 77: case 85: case 86: return 5;
        case 95: case 96: case 99: return 6;
        default: return 4;
      }
    };
    const char* tdate = dTime[1];
    int hcode[24];
    for (int h = 0; h < 24; h++) hcode[h] = -1;
    JsonArray hTime2 = doc["hourly"]["time"].as<JsonArray>();
    int hn2 = (int)hTime2.size();
    if (tdate) {
      for (int i = 0; i < hn2; i++) {
        const char* ts = hTime2[i];
        if (ts && strncmp(ts, tdate, 10) == 0) {
          int hh = atoi(ts + 11);
          if (hh >= 0 && hh < 24) {
            hcode[hh] = doc["hourly"]["weather_code"][i] | -1;
          }
        }
      }
    }
    int dk = kindOf(f.tomorrowCode);
    bool inDay = false;
    for (int h = 6; h < 18; h++) {
      if (hcode[h] >= 0 && kindOf(hcode[h]) == dk) inDay = true;
    }
    if (!inDay) {
      // 時間帯ごとの出現回数: 明け方 (0-5時) / 夜 (18-20時) / 夜遅く (21-23時)
      int cnt[3] = {0, 0, 0};
      for (int h = 0; h < 24; h++) {
        if (hcode[h] < 0 || kindOf(hcode[h]) != dk) continue;
        if (h < 6) cnt[0]++;
        else if (h < 21) cnt[1]++;
        else cnt[2]++;
      }
      // いちばん長く現れる時間帯を採る (同数なら遅い時間帯を優先)
      int best = -1, bestCnt = 0;
      for (int z = 0; z < 3; z++) {
        if (cnt[z] > 0 && cnt[z] >= bestCnt) { best = z; bestCnt = cnt[z]; }
      }
      if (best >= 0) {
        // 日中の最頻コードを代表にする
        int freq[100] = {0};
        for (int h = 6; h < 18; h++) {
          if (hcode[h] >= 0 && hcode[h] < 100) freq[hcode[h]]++;
        }
        int modal = -1, modalCnt = 0;
        for (int c = 0; c < 100; c++) {
          if (freq[c] > modalCnt) { modalCnt = freq[c]; modal = c; }
        }
        if (modal >= 0) {
          f.tomorrowDayCode = modal;
          f.tomorrowQual = best + 1;
        }
      }
    }
  }

  w.ok = true;
  Serial.printf("天気 OK (%.4f, %.4f): %s %.1f℃\n", lat, lon, weatherText(w.code), w.temp);
  return true;
}

// ============================================================
// 画面まわりの共通部品
// ============================================================
enum Screen {
  SCR_MAIN,
  SCR_MENU,
  SCR_WIFI_LIST,
  SCR_INPUT,
  SCR_CITY_LIST,
  SCR_CITY_MODE,
  SCR_PREF_LIST,
  SCR_TOWN_LIST,
  SCR_COUNTRY_LIST,
  SCR_WORLD_CITY_LIST,
  SCR_MESSAGE,
};
Screen screen = SCR_MAIN;

// ちらつき防止: 全ての描画はオフスクリーンキャンバス gfx に行い、
// 描き終わってから pushSprite で一括転送する (ダブルバッファリング)。
// 色は uint16_t (RGB565) で保持すること (uint32_t だと RGB888 誤解釈)。
M5Canvas canvas(&M5.Display);
bool canvasOk = false;

// 描画先の切り替え: 通常画面だけキャンバス経由 (ちらつき防止)、
// 設定系の画面はディスプレイへ直接描く (遷移が速い)。
// 各画面の描画関数の先頭で out を設定する。
lgfx::LGFXBase* out = &M5.Display;

// ---- 設定画面用フォント (VLW 36px、AA付き) ----
// 見出し・ボタン・一覧の「決まった文字列」はこちらで滑らかに描く。
// 読み込めなければ従来のビットマップ 36 にフォールバックする。
// SSID など任意の文字列は収録字に無い字があり得るので従来フォントのまま。
void setUiFont() {
  if (!out->loadFont(VLW_UI)) out->setFont(&fonts::lgfxJapanGothic_36);
}

// VLW_UI にそのコードポイントが収録されているか (字形表は unicode 昇順)
bool uiFontHas(uint32_t cp) {
  uint32_t n = ((uint32_t)VLW_UI[0] << 24) | ((uint32_t)VLW_UI[1] << 16) |
               ((uint32_t)VLW_UI[2] << 8) | (uint32_t)VLW_UI[3];
  int lo = 0, hi = (int)n - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    const uint8_t* r = VLW_UI + 24 + mid * 28;
    uint32_t v = ((uint32_t)r[0] << 24) | ((uint32_t)r[1] << 16) |
                 ((uint32_t)r[2] << 8) | (uint32_t)r[3];
    if (v == cp) return true;
    if (v < cp) lo = mid + 1; else hi = mid - 1;
  }
  return false;
}

// 文字列の全字が VLW_UI に収録されているか (UTF-8 をデコードして調べる)
bool uiFontCovers(const char* s) {
  const uint8_t* p = (const uint8_t*)s;
  while (*p) {
    uint32_t cp;
    if (*p < 0x80) { cp = *p++; }
    else if ((*p & 0xE0) == 0xC0) { cp = (*p & 0x1F); p++; cp = (cp << 6) | (*p & 0x3F); p++; }
    else if ((*p & 0xF0) == 0xE0) { cp = (*p & 0x0F); p++; cp = (cp << 6) | (*p & 0x3F); p++; cp = (cp << 6) | (*p & 0x3F); p++; }
    else if ((*p & 0xF8) == 0xF0) { cp = (*p & 0x07); p++; for (int i = 0; i < 3; i++) { cp = (cp << 6) | (*p & 0x3F); p++; } }
    else return false;
    if (!uiFontHas(cp)) return false;
  }
  return true;
}

void present() {
  if (canvasOk && out == (lgfx::LGFXBase*)&canvas) canvas.pushSprite(0, 0);
}

bool inRect(int px, int py, int x, int y, int w, int h) {
  return px >= x && px < x + w && py >= y && py < y + h;
}

// 角丸ボタン (白基調・モノクロ)。highlight=true は決定系の濃グレー反転。
void drawButton(int x, int y, int w, int h, const char* label, bool highlight = false) {
  if (highlight) {
    out->fillRoundRect(x, y, w, h, 10, out->color565(60, 60, 60));
    out->setTextColor(TFT_WHITE);
  } else {
    out->fillRoundRect(x, y, w, h, 10, out->color565(242, 242, 240));
    out->drawRoundRect(x, y, w, h, 10, out->color565(185, 185, 182));
    out->setTextColor(out->color565(51, 51, 51));
  }
  // 大きいボタン (高さ60以上) は VLW 36 で滑らかに、小さいボタンは従来の 24
  if (h >= 60) setUiFont();
  else out->setFont(&fonts::lgfxJapanGothic_24);
  out->setTextDatum(middle_center);
  out->drawString(label, x + w / 2, y + h / 2);
  out->setTextDatum(top_left);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
}

// 設定メニュー専用の行 (左揃え)。drawButton と同じ見た目で、
// ラベルを左端 +40 から描く。value があれば valOff の位置から値を描き、
// 行ごとに値の開始位置を揃える
void drawMenuRow(int x, int y, int w, int h, const char* label,
                 const char* value, int valOff) {
  out->fillRoundRect(x, y, w, h, 10, out->color565(242, 242, 240));
  out->drawRoundRect(x, y, w, h, 10, out->color565(185, 185, 182));
  out->setTextColor(out->color565(51, 51, 51));
  setUiFont();
  out->setTextDatum(middle_left);
  out->drawString(label, x + 40, y + h / 2);
  if (value) out->drawString(value, x + valOff, y + h / 2);
  out->setTextDatum(top_left);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
}

// スライドスイッチ (モノクロ、104x44)。オンは濃グレーの
// トラックにノブが右、オフは薄グレーにノブが左
void drawToggleSwitch(int x, int y, bool on) {
  out->fillRoundRect(x, y, 104, 44, 22,
                     on ? out->color565(95, 95, 95) : out->color565(215, 215, 212));
  int kx = on ? x + 104 - 22 : x + 22;
  out->fillCircle(kx, y + 22, 17, TFT_WHITE);
  out->drawCircle(kx, y + 22, 17, out->color565(170, 170, 168));
}

void drawStatus(const char* msg) {
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setTextDatum(top_left);
  out->setCursor(40, 40);
  out->println(msg);
  Serial.println(msg);
  present();
}

// ---- メッセージ画面 (OKボタンで msgNext へ) ----
char msgLine1[96] = "";
char msgLine2[96] = "";
Screen msgNext = SCR_MAIN;

void showMessage(const char* line1, const char* line2, Screen next) {
  strncpy(msgLine1, line1, sizeof(msgLine1) - 1);
  strncpy(msgLine2, line2 ? line2 : "", sizeof(msgLine2) - 1);
  msgNext = next;
  screen = SCR_MESSAGE;
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setTextDatum(middle_center);
  out->drawString(msgLine1, 640, 280);
  if (msgLine2[0]) {
    // 2行目は地名 (収録済み) のことも SSID (任意の文字列) のこともある。
    // 収録字で足りない場合は従来フォントに切り替える
    if (uiFontCovers(msgLine2)) setUiFont();
    else out->setFont(&fonts::lgfxJapanGothic_36);
    out->drawString(msgLine2, 640, 350);
  }
  out->setTextDatum(top_left);
  drawButton(490, 470, 300, 84, ui->ok, true);
  present();
}

// ============================================================
// アイコン描画 (フォントに頼らず図形で描く)
// ============================================================
enum IconKind { ICON_CLEAR, ICON_PARTLY, ICON_CLOUD, ICON_FOG, ICON_RAIN, ICON_SNOW, ICON_THUNDER };

IconKind iconKindFor(int code) {
  switch (code) {
    case 0:           return ICON_CLEAR;
    case 1: case 2:   return ICON_PARTLY;
    case 3:           return ICON_CLOUD;
    case 45: case 48: return ICON_FOG;
    case 71: case 73: case 75: case 77: case 85: case 86: return ICON_SNOW;
    case 95: case 96: case 99: return ICON_THUNDER;
    default:          return ICON_RAIN;  // 霧雨・雨・にわか雨など
  }
}

void drawSunShape(int cx, int cy, int r) {
  // 太陽の色は言語で切り替える: 日本語は小豆 #96424B、英語は金色 #C08A2E
  // (欧米では赤い太陽が猛暑・熱波の警告に見えることがあるため)
  uint16_t col = langEn ? out->color565(192, 138, 46)
                        : out->color565(150, 66, 75);
  for (int i = 0; i < 8; i++) {
    float a = (float)i * (float)M_PI / 4.0f;
    float ca = cosf(a), sa = sinf(a);
    float px = -sa, py = ca;  // 垂直方向
    int tipx = cx + (int)(ca * r * 1.55f);
    int tipy = cy + (int)(sa * r * 1.55f);
    int b1x = cx + (int)(ca * r * 1.15f + px * r * 0.22f);
    int b1y = cy + (int)(sa * r * 1.15f + py * r * 0.22f);
    int b2x = cx + (int)(ca * r * 1.15f - px * r * 0.22f);
    int b2y = cy + (int)(sa * r * 1.15f - py * r * 0.22f);
    out->fillTriangle(tipx, tipy, b1x, b1y, b2x, b2y, col);
  }
  out->fillCircle(cx, cy, r, col);
}

// 雲のシルエット。s は全体の幅の目安。
void drawCloudShape(int cx, int cy, int s, uint16_t col) {
  // ウェブ版の雲の比率に合わせた (円3つ + 幅いっぱいの角丸の帯)。
  // 底が広く平らで、低く安定したシルエットになる
  out->fillCircle(cx - (int)(s * 0.194f), cy + (int)(s * 0.091f), (int)(s * 0.181f), col);
  out->fillCircle(cx, cy - (int)(s * 0.030f), (int)(s * 0.242f), col);
  out->fillCircle(cx + (int)(s * 0.194f), cy + (int)(s * 0.103f), (int)(s * 0.157f), col);
  out->fillRoundRect(cx - (int)(s * 0.375f), cy + (int)(s * 0.079f),
                     (int)(s * 0.75f), (int)(s * 0.194f), (int)(s * 0.097f), col);
}

// 天気アイコン。cx, cy が中心、s は一辺の目安サイズ。
// 傘アイコン (日本の天気予報風): ドーム+波型の下端+中棒+J型の持ち手
void drawUmbrellaShape(int cx, int cy, int s, uint16_t col) {
  int R = (int)(s * 0.31f);
  // ドーム: 三角形ファンで半円を描く
  const int steps = 14;
  for (int i = 0; i < steps; i++) {
    float a1 = (float)M_PI * i / steps;
    float a2 = (float)M_PI * (i + 1) / steps;
    int x1 = cx + (int)(cosf(a1) * R), y1 = cy - (int)(sinf(a1) * R);
    int x2 = cx + (int)(cosf(a2) * R), y2 = cy - (int)(sinf(a2) * R);
    out->fillTriangle(cx, cy, x1, y1, x2, y2, col);
  }
  // 布の下端は水平 (ドームの直径がそのまま下端になる)
  // 露先 (てっぺんの突起)
  out->fillRect(cx - 1, cy - R - (int)(s * 0.07f), 3, (int)(s * 0.07f), col);
  // 中棒
  int yBot = cy + (int)(s * 0.22f);
  out->fillRect(cx - 1, cy, 3, yBot - cy, col);
  // 持ち手: J型フック (半円のポリライン+少し上向き)
  int hr = (int)(s * 0.085f);
  int hcx = cx - hr, hcy = yBot;
  int px = cx, py = yBot;
  for (int i = 1; i <= 8; i++) {
    float a = (float)M_PI * i / 8;
    int nx = hcx + (int)(cosf(a) * hr);
    int ny = hcy + (int)(sinf(a) * hr);
    out->drawLine(px, py, nx, ny, col);
    out->drawLine(px, py + 1, nx, ny + 1, col);
    px = nx; py = ny;
  }
  out->drawLine(px, py, px, py - (int)(s * 0.05f), col);
  out->drawLine(px + 1, py, px + 1, py - (int)(s * 0.05f), col);
}

// 雪の結晶 (単体アイコン)。6本の軸 + 二重の六角形 (内42%/外70%)
// + 先端の小枝 (付け根76%、長さ24%、40°)
void drawSnowCrystal(int cx, int cy, int s, uint16_t col) {
  float R = s * 0.40f;
  float dxs[6], dys[6];
  int tipX[6], tipY[6];
  for (int k = 0; k < 6; k++) {
    float a = (90.0f - 60.0f * k) * 3.14159265f / 180.0f;
    dxs[k] = cosf(a);
    dys[k] = -sinf(a);
    tipX[k] = cx + (int)(dxs[k] * R);
    tipY[k] = cy + (int)(dys[k] * R);
  }
  // 六角形の輪 (二重、2px相当): 各軸の同じ割合の位置を結ぶ
  const float hexF[2] = {0.42f, 0.70f};
  for (int h = 0; h < 2; h++) {
    float r = R * hexF[h];
    for (int k = 0; k < 6; k++) {
      int k2 = (k + 1) % 6;
      int x1 = cx + (int)(dxs[k] * r), y1 = cy + (int)(dys[k] * r);
      int x2 = cx + (int)(dxs[k2] * r), y2 = cy + (int)(dys[k2] * r);
      // 辺の外向き法線 (辺の中点方向) に1pxずらして2本描く
      float mx = (x1 + x2) / 2.0f - cx, my = (y1 + y2) / 2.0f - cy;
      float ml = sqrtf(mx * mx + my * my);
      int nx = (int)lroundf(mx / ml), ny = (int)lroundf(my / ml);
      out->drawLine(x1, y1, x2, y2, col);
      out->drawLine(x1 + nx, y1 + ny, x2 + nx, y2 + ny, col);
    }
  }
  // 先端の小枝 (2px相当)
  for (int k = 0; k < 6; k++) {
    float dx = dxs[k], dy = dys[k];
    float px = -dy, py = dx;
    int ox = (int)lroundf(px), oy = (int)lroundf(py);
    int bx = cx + (int)(dx * R * 0.76f), by = cy + (int)(dy * R * 0.76f);
    for (int sg = -1; sg <= 1; sg += 2) {
      int ex = bx + (int)((dx * 0.77f + sg * px * 0.64f) * R * 0.24f);
      int ey = by + (int)((dy * 0.77f + sg * py * 0.64f) * R * 0.24f);
      out->drawLine(bx, by, ex, ey, col);
      out->drawLine(bx + ox, by + oy, ex + ox, ey + oy, col);
    }
  }
  // 軸 (3本重ねて太らせる)
  for (int k = 0; k < 6; k++) {
    int ox = (int)lroundf(-dys[k]), oy = (int)lroundf(dxs[k]);
    for (int o = -1; o <= 1; o++) {
      out->drawLine(cx + ox * o, cy + oy * o, tipX[k] + ox * o, tipY[k] + oy * o, col);
    }
  }
  out->fillCircle(cx, cy, max(2, (int)(s * 0.03f)), col);
}

// 簡易ポリゴン塗りつぶし (スキャンライン法、稲妻用)
void fillPoly(const int* xs, const int* ys, int n, uint16_t col) {
  int minY = ys[0], maxY = ys[0];
  for (int i = 1; i < n; i++) {
    if (ys[i] < minY) minY = ys[i];
    if (ys[i] > maxY) maxY = ys[i];
  }
  for (int y = minY; y <= maxY; y++) {
    float nodes[8];
    int cnt = 0;
    for (int i = 0; i < n && cnt < 8; i++) {
      int j = (i + 1) % n;
      int y1 = ys[i], y2 = ys[j];
      int lo = y1 < y2 ? y1 : y2, hi = y1 < y2 ? y2 : y1;
      if (y >= lo && y < hi) {
        nodes[cnt++] = xs[i] + (float)(y - y1) / (float)(y2 - y1) * (float)(xs[j] - xs[i]);
      }
    }
    for (int a = 0; a + 1 < cnt; a++) {
      for (int b = a + 1; b < cnt; b++) {
        if (nodes[b] < nodes[a]) { float t = nodes[a]; nodes[a] = nodes[b]; nodes[b] = t; }
      }
    }
    for (int a = 0; a + 1 < cnt; a += 2) {
      out->drawLine((int)nodes[a], y, (int)nodes[a + 1], y, col);
    }
  }
}

void drawWeatherIcon(int cx, int cy, int s, int code) {
  uint16_t cloudCol = out->color565(128, 128, 125);  // 雲: 明るめグレー (藍の傘と区別)
  uint16_t rainCol = out->color565(46, 74, 107);   // 雨: 藍色 #2E4A6B
  switch (iconKindFor(code)) {
    case ICON_CLEAR:
      drawSunShape(cx, cy, (int)(s * 0.26f));
      break;
    case ICON_PARTLY:
      drawSunShape(cx - (int)(s * 0.20f), cy - (int)(s * 0.18f), (int)(s * 0.16f));
      drawCloudShape(cx + (int)(s * 0.06f), cy + (int)(s * 0.12f), (int)(s * 0.85f), cloudCol);
      break;
    case ICON_CLOUD:
      drawCloudShape(cx, cy, s, cloudCol);
      break;
    case ICON_FOG: {
      uint16_t fogCol = out->color565(163, 163, 160);  // 霧: 薄グレー #A3A3A0
      drawCloudShape(cx, cy - (int)(s * 0.20f), (int)(s * 0.82f), fogCol);
      // 太い線3本 (等長、少しずつ横にずらす)
      const float fogOff[3] = {-0.05f, 0.05f, -0.02f};
      int lh = max(3, (int)(s * 0.04f));
      for (int i = 0; i < 3; i++) {
        int y = cy + (int)(s * (0.16f + 0.15f * i));
        int x = cx - (int)(s * 0.28f) + (int)(s * fogOff[i]);
        out->fillRoundRect(x, y, (int)(s * 0.56f), lh, lh / 2, fogCol);
      }
      break;
    }
    case ICON_RAIN:
      drawUmbrellaShape(cx, cy, s, rainCol);
      // 傘の上に雨のしずく (長く・太くして目立たせる)
      for (int i = -1; i <= 1; i++) {
        int x = cx + (int)(i * s * 0.26f);
        for (int o = -1; o <= 2; o++) {
          out->drawLine(x + o, cy - (int)(s * 0.50f), x + o - (int)(s * 0.03f), cy - (int)(s * 0.36f), rainCol);
        }
      }
      break;
    case ICON_SNOW: {
      uint16_t snowCol = out->color565(110, 140, 160);  // 雪: 浅葱グレー #6E8CA0
      drawSnowCrystal(cx, cy, s, snowCol);
      break;
    }
    case ICON_THUNDER: {
      drawCloudShape(cx, cy - (int)(s * 0.14f), (int)(s * 0.9f), cloudCol);
      uint16_t bolt = out->color565(176, 125, 43);  // 稲妻: 黄土色 #B07D2B
      // Z型の稲妻を雲の手前に重ねる
      const float bp[6][2] = {{0.12f, -0.16f}, {-0.14f, 0.10f}, {-0.03f, 0.10f},
                              {-0.16f, 0.34f}, {0.16f, 0.02f}, {0.04f, 0.02f}};
      int by = cy + (int)(s * 0.10f);
      int xs[6], ys[6];
      for (int i = 0; i < 6; i++) {
        xs[i] = cx + (int)(bp[i][0] * s);
        ys[i] = by + (int)(bp[i][1] * s);
      }
      fillPoly(xs, ys, 6, bolt);
      break;
    }
  }
}

// 歯車アイコン (外周の凹凸を三角形の扇で描く)
void drawGearIcon(int cx, int cy, int r) {
  uint16_t col = out->color565(95, 95, 95);
  const int N = 32;
  float rin = r * 0.76f;
  int px[N], py[N];
  for (int i = 0; i < N; i++) {
    float a = (float)i / (float)N * 2.0f * (float)M_PI;
    float rad = (i % 4 == 1 || i % 4 == 2) ? (float)r : rin;
    px[i] = cx + (int)(cosf(a) * rad);
    py[i] = cy + (int)(sinf(a) * rad);
  }
  for (int i = 0; i < N; i++) {
    int j = (i + 1) % N;
    out->fillTriangle(cx, cy, px[i], py[i], px[j], py[j], col);
  }
  out->fillCircle(cx, cy, (int)(rin * 0.45f), TFT_WHITE);
}

// ---- メニュー用アイコン (v0.40: 図形の毎回描画) ----
// 太い線 (2x2 の4本重ね)
void drawThickLine(int x1, int y1, int x2, int y2, uint16_t col) {
  for (int dx = 0; dx <= 1; dx++) {
    for (int dy = 0; dy <= 1; dy++) {
      out->drawLine(x1 + dx, y1 + dy, x2 + dx, y2 + dy, col);
    }
  }
}

// 戻る: 曲がった矢印 (Uターン型)。cx, cy が中心、s は一辺の目安。
void drawBackArrowIcon(int cx, int cy, int s, uint16_t col) {
  float k = s / 24.0f;
  auto X = [&](float v) { return cx + (int)((v - 12.0f) * k); };
  auto Y = [&](float v) { return cy + (int)((v - 12.0f) * k); };
  // 矢印の頭
  drawThickLine(X(4), Y(9), X(9.5f), Y(3.5f), col);
  drawThickLine(X(4), Y(9), X(9.5f), Y(14.5f), col);
  // 上辺
  drawThickLine(X(4), Y(9), X(13), Y(9), col);
  // 右側の半円 (中心 (13,16)、半径7)
  int px = X(13), py = Y(9);
  for (int i = 1; i <= 10; i++) {
    float a = -90.0f + 180.0f * i / 10.0f;
    float rad = a * (float)M_PI / 180.0f;
    int nx = X(13.0f + 7.0f * cosf(rad));
    int ny = Y(16.0f + 7.0f * sinf(rad));
    drawThickLine(px, py, nx, ny, col);
    px = nx; py = ny;
  }
  // 下辺 (短く)
  drawThickLine(X(13), Y(23), X(9.5f), Y(23), col);
}

// 0〜100 の正規化座標で書いた多角形を、中心 (cx,cy)・一辺 s で塗る
void drawPolyNorm(int cx, int cy, int s, const float pts[][2], int n, uint16_t col) {
  int xs[16], ys[16];
  for (int i = 0; i < n; i++) {
    xs[i] = cx + (int)((pts[i][0] - 50.0f) * s / 100.0f);
    ys[i] = cy + (int)((pts[i][1] - 50.0f) * s / 100.0f);
  }
  fillPoly(xs, ys, n, col);
}

// 日本地図のシルエット (北海道は横長のひし形に簡略化)
void drawJapanIcon(int cx, int cy, int s, uint16_t col) {
  static const float hokkaido[][2] = {{58, 20}, {75, 9}, {94, 20}, {75, 31}};
  static const float honshu[][2] = {{61, 35}, {67, 44}, {58, 55}, {53, 60},
                                    {47, 59}, {43, 66}, {35, 68}, {27, 72},
                                    {17, 75}, {21, 66}, {31, 61}, {38, 55},
                                    {48, 51}, {54, 43}};
  static const float shikoku[][2] = {{33, 74}, {47, 73}, {45, 81}, {35, 81}};
  static const float kyushu[][2] = {{17, 77}, {29, 77}, {31, 88}, {22, 95}, {13, 88}};
  drawPolyNorm(cx, cy, s, hokkaido, 4, col);
  drawPolyNorm(cx, cy, s, honshu, 14, col);
  drawPolyNorm(cx, cy, s, shikoku, 4, col);
  drawPolyNorm(cx, cy, s, kyushu, 5, col);
}

// 地球儀 (円 + 縦の楕円 + 横線2本の最小構成)
void drawGlobeIcon(int cx, int cy, int s, uint16_t col) {
  int r = s / 2 - 1;
  out->drawCircle(cx, cy, r, col);
  out->drawCircle(cx, cy, r - 1, col);
  int rx = (int)(r * 0.45f);
  out->drawEllipse(cx, cy, rx, r, col);
  out->drawEllipse(cx, cy, rx - 1, r - 1, col);
  int dy = (int)(r * 0.45f);
  int half = (int)sqrtf((float)(r * r - dy * dy));
  for (int sg = -1; sg <= 1; sg += 2) {
    out->drawLine(cx - half, cy + sg * dy, cx + half, cy + sg * dy, col);
    out->drawLine(cx - half, cy + sg * dy + 1, cx + half, cy + sg * dy + 1, col);
  }
}

enum BtnIcon { BICON_BACK, BICON_JAPAN, BICON_GLOBE };

// アイコン+文字のボタン (見た目は drawButton と同じ白基調・モノクロ)。
// アイコンと文字をひと組として中央に置く。
void drawIconButton(int x, int y, int w, int h, const char* label, BtnIcon icon) {
  out->fillRoundRect(x, y, w, h, 10, out->color565(242, 242, 240));
  out->drawRoundRect(x, y, w, h, 10, out->color565(185, 185, 182));
  uint16_t iconCol = out->color565(95, 95, 95);
  setUiFont();
  const int iconS = 36, gap = 12;
  int tw = out->textWidth(label);
  int sx = x + (w - (iconS + gap + tw)) / 2;
  int cy = y + h / 2;
  switch (icon) {
    case BICON_BACK:  drawBackArrowIcon(sx + iconS / 2, cy, iconS, iconCol); break;
    case BICON_JAPAN: drawJapanIcon(sx + iconS / 2, cy, iconS, iconCol); break;
    case BICON_GLOBE: drawGlobeIcon(sx + iconS / 2, cy, iconS, iconCol); break;
  }
  out->setTextColor(out->color565(51, 51, 51));
  out->setTextDatum(middle_left);
  out->drawString(label, sx + iconS + gap, cy);
  out->setTextDatum(top_left);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
}

// ============================================================
// 明日ボックスの天気名。daily の天気が日中に出ない場合 (例: 霧雨が
// 23時だけ) は、日中の代表を主役にして時間帯を添える:
//   日本語: 主「晴れ」+ 副「夜遅く霧雨」
//   英語:   主 "Clear" + 副 "drizzle late at night"
// 注記が不要な日は主だけ (副は空)。アイコンも主役に合わせる
void tomorrowLabels(Forecast& tf, char* mainBuf, size_t mainN,
                    char* subBuf, size_t subN) {
  const char* daily = weatherText(tf.tomorrowCode);
  subBuf[0] = '\0';
  if (tf.tomorrowQual > 0 && tf.tomorrowDayCode >= 0) {
    const char* q = tf.tomorrowQual == 1 ? ui->qualEarly
                  : tf.tomorrowQual == 2 ? ui->qualNight
                                         : ui->qualLate;
    snprintf(mainBuf, mainN, "%s", weatherText(tf.tomorrowDayCode));
    if (langEn) {
      char low[48];
      snprintf(low, sizeof(low), "%s", daily);
      if (low[0] >= 'A' && low[0] <= 'Z') low[0] += 'a' - 'A';
      snprintf(subBuf, subN, "%s %s", low, q);
    } else {
      snprintf(subBuf, subN, "%s%s", q, daily);
    }
  } else {
    snprintf(mainBuf, mainN, "%s", daily);
  }
}

int tomorrowIconCode(Forecast& tf) {
  return (tf.tomorrowQual > 0 && tf.tomorrowDayCode >= 0)
             ? tf.tomorrowDayCode
             : tf.tomorrowCode;
}

// 通常画面 (時計 + 天気)
// ============================================================
const int GEAR_X = 1136, GEAR_Y = 10, GEAR_W = 128, GEAR_H = 52;

void drawGearButton() {
  out->fillRoundRect(GEAR_X, GEAR_Y, GEAR_W, GEAR_H, 12, out->color565(242, 242, 240));
  drawGearIcon(GEAR_X + GEAR_W / 2, GEAR_Y + GEAR_H / 2, 18);
}

void drawScreen() {
  out = canvasOk ? (lgfx::LGFXBase*)&canvas : &M5.Display;
  menuInfoShown = false;  // 通常画面に戻ったら接続情報は非表示に戻す
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  uint16_t lineCol = out->color565(215, 215, 212);
  uint16_t cellCol = out->color565(246, 246, 244);
  uint16_t subCol = out->color565(130, 130, 128);

  struct tm now;
  if (!getLocalTime(&now, 0)) {
    // 時刻がまだ取れていない (Wi-Fi未接続など)
    out->setFont(&fonts::lgfxJapanGothic_36);
    out->setCursor(48, 200);
    out->println(ui->timeNotSynced);
    out->setFont(&fonts::lgfxJapanGothic_24);
    out->setCursor(48, 280);
    out->println(ui->needWifi);
    drawGearButton();
    present();
    return;
  }

  // 表示フォーカス: 大きく出す地点 (dw/df) とボックスに出す地点
  // (bw/bf)。設定上の第1/第2は変えず、参照先だけを切り替える
  const bool foc = dualActive() && focusSecond;
  Weather& dw = foc ? weather2 : weather;
  Forecast& df = foc ? fc2 : fc;
  Weather& bw = foc ? weather : weather2;
  Forecast& bf = foc ? fc : fc2;
  const char* mainName = foc ? settings.place2Name : settings.placeName;
  const char* boxName = foc ? settings.placeName : settings.place2Name;
  const char* boxTz = foc ? settings.tz : settings.tz2;

  // ---- ヘッダー: 日付・曜日・(祝日)・地点 ----
  out->setFont(&fonts::lgfxJapanGothic_36);
  char dateBuf[40];
  snprintf(dateBuf, sizeof(dateBuf), "%d/%d/%d (%s)", now.tm_year + 1900,
           now.tm_mon + 1, now.tm_mday,
           langEn ? WD_EN[now.tm_wday] : WD_JA[now.tm_wday]);
  out->setCursor(40, 16);
  out->print(dateBuf);
  int placeX = 40 + out->textWidth(dateBuf) + 20;
  // 祝日は地点が日本のときだけ、日付の横に小豆色で小さく出す
  if (placeIsJapan()) {
    int hi = holidayIndex(now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
    if (hi >= 0) {
      const char* hol = langEn ? HOL_EN[hi] : HOL_JA[hi];
      out->setFont(&fonts::lgfxJapanGothic_24);
      out->setTextColor(out->color565(150, 66, 75), TFT_WHITE);  // 小豆色
      out->setCursor(placeX, 26);
      out->print(hol);
      placeX += out->textWidth(hol) + 20;
      out->setFont(&fonts::lgfxJapanGothic_36);
      out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
    }
  }
  out->setCursor(placeX, 16);
  out->print(mainName);
  out->drawLine(40, 72, 1240, 72, lineCol);

  // ---- 左列: 時計 (秒は小さく、下端を揃えて右に) ----
  // 時計は滑らかな VLW フォントで描く (読み込めなければ従来のビットマップ)
  char clockBuf[8];
  snprintf(clockBuf, sizeof(clockBuf), "%02d:%02d", now.tm_hour, now.tm_min);
  secSmooth = out->loadFont(VLW_CLOCK);
  if (secSmooth) {
    out->setTextDatum(top_left);
    out->setTextSize(1);
    out->setCursor(40, 96);
    out->print(clockBuf);
    secX = 40 + out->textWidth(clockBuf) + 14;
    secY = 96 + VLW_CLOCK_ASCENT - VLW_SEC_ASCENT;
    out->loadFont(VLW_SEC);
    out->setCursor(secX, secY);
    out->printf(":%02d", now.tm_sec);
    out->setFont(&fonts::lgfxJapanGothic_36);
  } else {
    secX = 344;
    secY = 164;
    out->setFont(&fonts::lgfxJapanGothic_40);
    out->setTextSize(3);
    out->setCursor(40, 96);
    out->print(clockBuf);
    out->setTextSize(1);
    out->setCursor(secX, secY);
    out->printf(":%02d", now.tm_sec);
  }

  // 第2地点の現地時刻 (表示用に文字列化しておく。TZ はすぐ元に戻す)
  char boxTime[8] = "";
  if (dualActive()) {
    setenv("TZ", boxTz, 1);
    tzset();
    struct tm t2;
    time_t tt = time(nullptr);
    localtime_r(&tt, &t2);
    snprintf(boxTime, sizeof(boxTime), "%02d:%02d", t2.tm_hour, t2.tm_min);
    setenv("TZ", focusTz(), 1);
    tzset();
  }

  if (dw.ok) {
    // ---- 左列: 現在の天気 (アイコン + 気温 + 天気名) ----
    drawWeatherIcon(115, 296, 100, dw.code);
    if (out->loadFont(VLW_TEMP)) {
      out->setTextSize(1);
      out->setCursor(200, 240);
      out->printf("%.0f℃", dw.temp);
    } else {
      out->setFont(&fonts::lgfxJapanGothic_40);
      out->setTextSize(2);
      out->setCursor(200, 240);
      out->printf("%.0f℃", dw.temp);
      out->setTextSize(1);
    }
    out->setFont(&fonts::lgfxJapanGothic_36);
    out->setCursor(200, 314);
    out->printf("%s", weatherText(dw.code));

    if (dualActive()) {
      // ---- 2地点表示: 今日の詳細は時計の右隣へ (第1地点の情報は左側に集約) ----
      out->setFont(&fonts::lgfxJapanGothic_24);
      out->setTextColor(subCol, TFT_WHITE);
      out->setCursor(520, 92);
      out->println(ui->today);
      out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
      out->setCursor(520, 124);
      out->printf("%s %.0f℃ / %s %.0f℃", ui->high, dw.maxTemp, ui->low, dw.minTemp);
      if (df.todayPop >= 0) {
        out->setCursor(520, 164);
        out->printf("%s %d%%", ui->precip, df.todayPop);
      }
      out->setCursor(520, 196);
      out->printf("%s %d%%  %s %.0f km/h", ui->humidity, dw.humidity, ui->wind, dw.wind);

      // ---- 2地点表示: 明日ボックス (今日詳細の下。幅が狭いため降水確率は省略) ----
      out->drawRoundRect(520, 244, 280, 104, 10, out->color565(185, 185, 182));
      out->setFont(&fonts::lgfxJapanGothic_24);
      out->setTextColor(subCol, TFT_WHITE);
      out->setCursor(532, 252);
      out->println(langEn ? WD_EN[(now.tm_wday + 1) % 7] : ui->tomorrow);
      out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
      if (df.tomorrowCode >= 0) {
        // v0.40.1: アイコンを少し小さく・上へ、最高/最低行を下へ。
        // 行がアイコンの下端に重なって隠れる問題への対処 (箱の中だけで調整)
        drawWeatherIcon(556, 296, 40, tomorrowIconCode(df));
        char tMain[64], tSub[96];
        tomorrowLabels(df, tMain, sizeof(tMain), tSub, sizeof(tSub));
        auto printFit = [&](const char* s, int x, int y) {
          int w = out->textWidth(s);
          out->setTextSize(w > 200 ? 200.0f / (float)w : 1.0f);
          out->setCursor(x, y);
          out->printf("%s", s);
          out->setTextSize(1);
        };
        if (tSub[0] != '\0') {
          // 時間帯注記がある日は2行: 日中の天気 / 時間帯 + daily
          printFit(tMain, 586, 264);
          printFit(tSub, 586, 292);
        } else {
          printFit(tMain, 586, 270);
        }
        out->setCursor(532, 320);
        out->printf("%s %.0f℃ / %s %.0f℃", ui->high, df.tomorrowMax, ui->low, df.tomorrowMin);
      }

      // ---- 地点ボックス (右端。タップで表示フォーカスを切り替え) ----
      out->drawRoundRect(912, 84, 328, 264, 12, out->color565(120, 120, 118));
      out->setFont(&fonts::lgfxJapanGothic_36);
      out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
      // 地名は行いっぱい (296px) を使い、実測幅に合わせて縮小する
      {
        int nw = out->textWidth(boxName);
        out->setTextSize(nw > 296 ? 296.0f / nw : 1.0f);
      }
      out->setCursor(928, 94);
      out->print(boxName);
      out->setTextSize(1);
      // 現地時刻は地名の下の行に右寄せ (長い地名と重ねない)
      out->setFont(&fonts::lgfxJapanGothic_24);
      out->setTextColor(subCol, TFT_WHITE);
      out->setTextDatum(top_right);
      out->drawString(boxTime, 1224, 140);
      out->setTextDatum(top_left);
      out->setFont(&fonts::lgfxJapanGothic_24);
      out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
      if (bw.ok) {
        drawWeatherIcon(984, 196, 100, bw.code);
        out->setFont(&fonts::lgfxJapanGothic_36);
        out->setCursor(1052, 164);
        out->printf("%.0f℃", bw.temp);
        out->setFont(&fonts::lgfxJapanGothic_24);
        const char* w2t = weatherText(bw.code);
        out->setTextSize(out->textWidth(w2t) > 172 ? 0.75f : 1.0f);
        out->setCursor(1052, 216);
        out->printf("%s", w2t);
        out->setTextSize(1);
        out->setCursor(928, 288);
        out->printf("%s %.0f℃ / %s %.0f℃", ui->high, bw.maxTemp, ui->low, bw.minTemp);
        if (bf.todayPop >= 0) {
          out->setCursor(928, 318);
          out->printf("%s %d%%", ui->precip, bf.todayPop);
        }
      } else {
        out->setTextColor(subCol, TFT_WHITE);
        out->setCursor(928, 196);
        out->print("--");
        out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
      }
    } else {
    // ---- 右列: 今日の詳細 (降水確率を上へ、湿度・風は1行) ----
    out->setFont(&fonts::lgfxJapanGothic_24);
    out->setTextColor(subCol, TFT_WHITE);
    out->setCursor(660, 92);
    out->println(ui->today);
    out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
    out->setFont(&fonts::lgfxJapanGothic_36);
    out->setCursor(660, 124);
    out->printf("%s %.0f℃ / %s %.0f℃", ui->high, dw.maxTemp, ui->low, dw.minTemp);
    out->setFont(&fonts::lgfxJapanGothic_24);
    if (df.todayPop >= 0) {
      out->setCursor(660, 176);
      out->printf("%s %d%%", ui->precip, df.todayPop);
    }
    out->setCursor(660, 208);
    out->printf("%s %d%%  %s %.0f km/h", ui->humidity, dw.humidity, ui->wind, dw.wind);

    // ---- 右列: 明日のボックス (薄型) ----
    out->drawRoundRect(660, 244, 580, 92, 10, out->color565(185, 185, 182));
    out->setFont(&fonts::lgfxJapanGothic_24);
    out->setTextColor(subCol, TFT_WHITE);
    out->setCursor(684, 254);
    // 英語では "Tomorrow" が長くて天気名に隠れるため、明日の曜日名で表示
    // (週間予報と同じ方式。日本語は「明日」のまま)
    out->println(langEn ? WD_EN[(now.tm_wday + 1) % 7] : ui->tomorrow);
    out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
    if (df.tomorrowCode >= 0) {
      drawWeatherIcon(716, 302, 52, tomorrowIconCode(df));
      out->setFont(&fonts::lgfxJapanGothic_36);
      char tMain[64], tSub[96];
      tomorrowLabels(df, tMain, sizeof(tMain), tSub, sizeof(tSub));
      char full[160];
      if (tSub[0] != '\0') {
        snprintf(full, sizeof(full), langEn ? "%s, %s" : "%s %s", tMain, tSub);
      } else {
        snprintf(full, sizeof(full), "%s", tMain);
      }
      int fw = out->textWidth(full);
      out->setTextSize(fw > 470 ? 470.0f / (float)fw : 1.0f);
      out->setCursor(760, 258);
      out->printf("%s", full);
      out->setTextSize(1);
      out->setFont(&fonts::lgfxJapanGothic_24);
      out->setCursor(760, 302);
      if (df.tomorrowPop >= 0) {
        out->printf("%s %.0f℃ / %s %.0f℃  %s %d%%", ui->high, df.tomorrowMax, ui->low,
                          df.tomorrowMin, ui->precip, df.tomorrowPop);
      } else {
        out->printf("%s %.0f℃ / %s %.0f℃", ui->high, df.tomorrowMax, ui->low, df.tomorrowMin);
      }
    }
    }  // dualActive() でない場合ここまで
  } else {
    out->setFont(&fonts::lgfxJapanGothic_36);
    out->setCursor(40, 280);
    out->println(ui->fetching);
    if (lastWeatherError[0] != '\0') {
      out->setFont(&fonts::lgfxJapanGothic_24);
      out->setTextColor(out->color565(200, 100, 0), TFT_WHITE);
      out->setCursor(40, 340);
      out->printf("%s: %s", langEn ? "Failed" : "取得失敗", lastWeatherError);
      out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
    }
  }
  out->drawLine(40, 362, 1240, 362, lineCol);

  // ---- 中段: 3時間ごと (0/3/…/21時固定、今日と明日の2行) ----
  // 左端に行ラベル (今日/明日)、過ぎたコマは薄く、今のコマは枠付き。
  // 時刻ラベルは1行目だけ (2行目も同じ時刻並びのため)
  if (dw.ok && df.slotsOk) {
    int curBlock = (now.tm_hour / 3) * 3;
    // ---- 「これから雨」の帯 (グリッドの上、第1地点のみ) ----
    // 今日の残りのコマで、降水確率30%以上かつ雨・雪・雷雨の最初のコマを
    // 知らせる。帯のスペース (y362〜394) は常時確保してあり、雨の予報が
    // ない日は帯の中身だけが消える (グリッドの位置は動かない)。
    for (int k = 0; k < 8; k++) {
      const Forecast::Slot& sl = df.slots[k];
      if (sl.hour < curBlock || sl.pop < 30 || sl.code < 0) continue;
      IconKind kd = iconKindFor(sl.code);
      if (kd != ICON_RAIN && kd != ICON_SNOW && kd != ICON_THUNDER) continue;
      bool snow = (kd == ICON_SNOW);
      if (snow) {
        drawSnowCrystal(64, 380, 30, out->color565(110, 140, 160));
      } else {
        drawUmbrellaShape(64, 384, 34, out->color565(46, 74, 107));
      }
      out->setFont(&fonts::lgfxJapanGothic_24);
      out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
      out->setCursor(96, 368);
      if (langEn) {
        out->printf(snow ? "Snow from %d:00" : "Rain from %d:00", sl.hour);
      } else {
        out->printf("%d時ごろから%s", sl.hour, snow ? "雪" : "雨");
      }
      break;
    }
    const int rowY[2] = {394, 490};
    out->setFont(&fonts::lgfxJapanGothic_24);
    for (int d = 0; d < 2; d++) {
      int y = rowY[d];
      out->setTextColor(subCol, TFT_WHITE);
      out->setTextDatum(middle_left);
      out->drawString(d == 0 ? ui->today
                             : (langEn ? WD_EN[(now.tm_wday + 1) % 7] : ui->tomorrow),
                      36, y + 47);
      out->setTextDatum(top_left);
      int iconCy = (d == 0) ? y + 60 : y + 54;
      int iconS = (d == 0) ? 60 : 64;
      int tempY = (d == 0) ? y + 34 : y + 24;
      int popY = (d == 0) ? y + 62 : y + 52;
      int soloY = (d == 0) ? y + 48 : y + 38;
      for (int k = 0; k < 8; k++) {
        const Forecast::Slot& sl = df.slots[d * 8 + k];
        int x = 96 + k * (138 + 6);
        bool past = (d == 0 && sl.hour < curBlock);
        bool cur = (d == 0 && sl.hour == curBlock);
        if (!past) out->fillRoundRect(x, y, 138, 94, 8, cellCol);
        if (cur) out->drawRoundRect(x, y, 138, 94, 8, out->color565(120, 120, 118));
        char buf[40];
        // 背景色を指定しない (透明): セルのグレー地に白い矩形が出ないように
        out->setTextColor(past ? subCol : out->color565(51, 51, 51));
        if (d == 0) {
          if (langEn) {
            snprintf(buf, sizeof(buf), "%02d:00", sl.hour);
          } else {
            snprintf(buf, sizeof(buf), "%d時", sl.hour);
          }
          out->setTextDatum(top_center);
          out->drawString(buf, x + 69, y + 6);
          out->setTextDatum(top_left);
        }
        if (sl.code >= 0) {
          drawWeatherIcon(x + 34, iconCy, iconS, sl.code);
          // 数字と記号を分けて描く (B案): 数字は右揃え、記号はその直後。
          // 気温と降水確率で数字の桁と記号の位置が両方揃う
          out->setTextDatum(top_right);
          snprintf(buf, sizeof(buf), "%.0f", sl.temp);
          if (sl.pop >= 0) {
            out->drawString(buf, x + 106, tempY);
            snprintf(buf, sizeof(buf), "%d", sl.pop);
            out->drawString(buf, x + 106, popY);
          } else {
            out->drawString(buf, x + 106, soloY);
          }
          out->setTextDatum(top_left);
          out->drawString("℃", x + 106, (sl.pop >= 0) ? tempY : soloY);
          if (sl.pop >= 0) out->drawString("%", x + 106, popY);
        }
      }
    }
  }
  out->drawLine(40, 590, 1240, 590, lineCol);

  // ---- 下段: 週間予報 (7日) ----
  // レイアウト: 上段に曜日ラベル、下段は左=アイコン / 右=最高・最低の2行
  if (dw.ok && df.weekOk) {
    // 週間ゾーンは帯パネルで区切る (3時間ごとグリッドとの差別化)。
    // セルはパネルの上で白にし、塗りのグリッドと質感を分ける
    out->fillRoundRect(28, 598, 1224, 93, 10, out->color565(238, 238, 236));
    out->setFont(&fonts::lgfxJapanGothic_24);
    for (int i = 0; i < 7; i++) {
      int x = 38 + i * (166 + 7);
      int cx = x + 83;
      out->fillRoundRect(x, 606, 166, 80, 8, TFT_WHITE);
      if (i == 0) out->drawRoundRect(x, 606, 166, 80, 8, out->color565(120, 120, 118));
      out->setTextColor(out->color565(51, 51, 51));
      out->setTextDatum(top_center);
      out->drawString(i == 0 ? ui->today : (langEn ? WD_EN[df.weekWday[i]] : WD_JA[df.weekWday[i]]), cx, 610);
      out->setTextDatum(top_left);
      drawWeatherIcon(x + 36, 660, 58, df.weekCode[i]);
      char buf[40];
      out->setTextDatum(top_right);  // 気温は右揃え (マイナスでも桁が揃う)
      snprintf(buf, sizeof(buf), "%.0f℃", df.weekMax[i]);
      out->drawString(buf, x + 136, 636);
      out->setTextColor(subCol);
      snprintf(buf, sizeof(buf), "%.0f℃", df.weekMin[i]);
      out->drawString(buf, x + 136, 660);
      out->setTextDatum(top_left);
      out->setTextColor(out->color565(51, 51, 51));
    }
  }

  // ---- フッター (キャッシュ表示中だけ取得日時を出す) ----
  if (showingCache && cacheFetchedAt > 0) {
    struct tm ft;
    localtime_r(&cacheFetchedAt, &ft);
    out->setFont(&fonts::lgfxJapanGothic_24);
    out->setTextColor(subCol, TFT_WHITE);
    out->setCursor(48, 690);
    out->printf("%s %d/%d %02d:%02d", ui->cachedLabel, ft.tm_mon + 1, ft.tm_mday, ft.tm_hour, ft.tm_min);
  }
  drawGearButton();
  present();
}

// 読み込み中オーバーレイ (今日・明日エリアに被せる)。
// 天気取得は画面更新もタッチ検出も止める処理なので、始める前に
// ディスプレイへ直接描いて知らせる。通常画面の再描画で自然に消える。
// v0.40: 2地点表示では今日詳細が時計の右隣 (x520) へ移っているので、
// オーバーレイを左へ広げて今日・明日・第2地点の上帯全体を隠す。
void drawLoadingOverlay() {
  int ox = dualActive() ? 508 : 652;
  int ow = 1248 - ox;
  M5.Display.fillRoundRect(ox, 84, ow, 264, 12, TFT_WHITE);
  M5.Display.drawRoundRect(ox, 84, ow, 264, 12, M5.Display.color565(150, 150, 148));
  M5.Display.setTextColor(M5.Display.color565(51, 51, 51), TFT_WHITE);
  M5.Display.setFont(&fonts::lgfxJapanGothic_36);
  M5.Display.setTextDatum(middle_center);
  M5.Display.drawString(ui->loading, ox + ow / 2, 216);
  M5.Display.setTextDatum(top_left);
}

// ============================================================
// 設定メニュー
// ============================================================
const int MENU_X = 240, MENU_W = 800, MENU_H = 92;
const int MENU_Y[5] = {118, 218, 318, 418, 518};
// 接続情報の表示切替ボタン (画面一番下の帯 y664..704、右下の [画面保存] と下端を揃える)。
// 既定は非表示で SSID/IP は動画・写真に写らない。[接続情報を表示] でその場限り出す
const int INFO_BTN_Y = 664, INFO_BTN_H = 40;
const int INFO_SHOW_W = 280, INFO_HIDE_W = 110;

void drawMenu() {
  screen = SCR_MENU;
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  out->setFont(&fonts::lgfxJapanGothic_36);
  out->setCursor(48, 48);
  out->println(ui->settings);

  char line[128];
  char curSsid[40];
  if (WiFi.status() == WL_CONNECTED) {
    strncpy(curSsid, WiFi.SSID().c_str(), sizeof(curSsid) - 1);
    curSsid[sizeof(curSsid) - 1] = '\0';
  } else {
    strncpy(curSsid, settings.ssid[0] ? settings.ssid : ui->notConnected, sizeof(curSsid) - 1);
    curSsid[sizeof(curSsid) - 1] = '\0';
  }
  // 設定の行は左揃え (中央揃えだと値の長さで開始位置が揃わず、
  // ちぐはぐに見えるため)。値は開始位置を固定して並べる
  const int valOff = langEn ? 300 : 255;
  char lab[64];
  // Wi-Fiボタンには SSID を出さない (記事写真への写り込み対策)
  drawMenuRow(MENU_X, MENU_Y[0], MENU_W, MENU_H, ui->wifi, nullptr, 0);
  // 第1地点 / 第2地点 (タップで都市選択へ。ウェブ版の構成に合わせ、
  // 設定のトップに2つの地点とオン/オフを並べる)
  snprintf(lab, sizeof(lab), "%s:", ui->firstPlace);
  drawMenuRow(MENU_X, MENU_Y[1], MENU_W, MENU_H, lab, settings.placeName, valOff);
  snprintf(lab, sizeof(lab), "%s:", ui->secondPlace);
  drawMenuRow(MENU_X, MENU_Y[2], MENU_W, MENU_H, lab,
              settings.place2Name[0] != '\0' ? settings.place2Name : ui->notSet,
              valOff);
  // 2地点表示はスライドスイッチで (行のどこをタップしても切り替わる)
  drawMenuRow(MENU_X, MENU_Y[3], MENU_W, MENU_H, ui->dualMode, nullptr, 0);
  drawToggleSwitch(MENU_X + MENU_W - 40 - 104,
                   MENU_Y[3] + (MENU_H - 44) / 2, settings.dual);
  // 言語: ラベルは常時日英併記。右端に現在の言語を濃く、
  // 切り替え先を薄く並べる (タップで入れ替わる)
  drawMenuRow(MENU_X, MENU_Y[4], MENU_W, MENU_H,
              langEn ? "Language / 言語" : "言語 / Language", nullptr, 0);
  {
    const char* cur = langEn ? "English" : "日本語";
    const char* other = langEn ? "日本語" : "English";
    setUiFont();
    int wCur = out->textWidth(cur);
    int wSep = out->textWidth(" / ");
    int wOther = out->textWidth(other);
    int sx = MENU_X + MENU_W - 40 - (wCur + wSep + wOther);
    int cy = MENU_Y[4] + MENU_H / 2;
    out->setTextDatum(middle_left);
    out->setTextColor(out->color565(51, 51, 51));
    out->drawString(cur, sx, cy);
    out->setTextColor(out->color565(150, 150, 148));
    out->drawString(" / ", sx + wCur, cy);
    out->drawString(other, sx + wCur + wSep, cy);
    out->setTextDatum(top_left);
    out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  }
  // 戻るは右下のフッター ([画面保存] の左隣、一覧画面の戻ると同じ流儀)
  drawIconButton(820, 632, 200, 72, ui->back, BICON_BACK);

  // 接続情報 (SSID/IP)。既定は非表示 (動画・記事写真に写さないため)。
  // [接続情報を表示] を押したときだけ、その場限り表示する。通常画面に戻ると非表示に戻る。
  if (menuInfoShown) {
    if (WiFi.status() == WL_CONNECTED) {
      snprintf(line, sizeof(line), "Wi-Fi: %s  IP: %s", curSsid,
               WiFi.localIP().toString().c_str());
    } else {
      snprintf(line, sizeof(line), "Wi-Fi: %s", ui->notConnected);
    }
    out->setFont(&fonts::lgfxJapanGothic_24);
    out->setTextColor(out->color565(130, 130, 128), TFT_WHITE);
    out->setCursor(48, 672);
    out->print(line);
    out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
    infoBtnX = 48 + out->textWidth(line) + 16;
    infoBtnW = INFO_HIDE_W;
    drawButton(infoBtnX, INFO_BTN_Y, infoBtnW, INFO_BTN_H, ui->hideInfo);
  } else {
    infoBtnX = 48;
    infoBtnW = INFO_SHOW_W;
    drawButton(infoBtnX, INFO_BTN_Y, infoBtnW, INFO_BTN_H, ui->showInfo);
  }

  if (!sdReady) {
    out->setFont(&fonts::lgfxJapanGothic_24);
    out->setTextColor(out->color565(200, 100, 0), TFT_WHITE);
    out->setCursor(48, 628);
    out->println(ui->sdMissing);
    out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  }

  // 画面保存ボタン (右下、他の画面の戻るボタンと位置を揃える)
  if (sdReady && CAPTURE_BUTTON) {
    drawButton(1040, 632, 200, 72, ui->capture);
  }
  present();
}

// 言語の切り替え (日本語 ⇔ 英語)。保存してメニューを新しい言語で描き直す
void toggleLanguage() {
  strncpy(settings.lang, langEn ? "ja" : "en", sizeof(settings.lang) - 1);
  settings.lang[sizeof(settings.lang) - 1] = '\0';
  applyLang();
  saveSdSettings();
  drawMenu();
}

// ============================================================
// 画面保存 (通常画面を BMP で SD へ。UI 指示や記事用の素材)
// ============================================================
bool saveCanvasBmp(const char* path) {
  File f = SD_MMC.open(path, FILE_WRITE);
  if (!f) return false;
  const int W = 1280, H = 720;
  uint32_t imgSize = (uint32_t)W * H * 3;
  uint8_t hdr[54] = {0};
  auto put16 = [&](int off, uint16_t v) { memcpy(hdr + off, &v, 2); };
  auto put32 = [&](int off, uint32_t v) { memcpy(hdr + off, &v, 4); };
  hdr[0] = 'B';
  hdr[1] = 'M';
  put32(2, 54 + imgSize);   // ファイルサイズ
  put32(10, 54);            // 画像データの開始位置
  put32(14, 40);            // 情報ヘッダサイズ
  put32(18, W);
  put32(22, (uint32_t)(-H));  // 負の高さ = 上から下に格納 (top-down)
  put16(26, 1);             // プレーン数
  put16(28, 24);            // 24bit カラー
  put32(34, imgSize);
  f.write(hdr, sizeof(hdr));
  static uint8_t row[1280 * 3];
  for (int y = 0; y < H; y++) {
    canvas.readRectRGB(0, y, W, 1, row);
    for (int x = 0; x < W; x++) {  // RGB → BGR (BMP の並び)
      uint8_t t = row[x * 3];
      row[x * 3] = row[x * 3 + 2];
      row[x * 3 + 2] = t;
    }
    f.write(row, sizeof(row));
  }
  f.close();
  return true;
}

void captureScreen() {
  // 通常画面をキャンバスに描き直し、その内容を保存する
  // (設定画面のボタン類は写らない)
  screen = SCR_MAIN;
  drawScreen();
  if (!canvasOk || !sdReady) {
    showMessage(langEn ? "Capture failed" : "保存できませんでした", ui->sdMissing, SCR_MENU);
    return;
  }
  if (!SD_MMC.exists(SETTINGS_DIR)) SD_MMC.mkdir(SETTINGS_DIR);
  char name[48];
  struct tm now;
  if (getLocalTime(&now, 0)) {
    snprintf(name, sizeof(name), "shot_%04d%02d%02d_%02d%02d%02d.bmp",
             now.tm_year + 1900, now.tm_mon + 1, now.tm_mday,
             now.tm_hour, now.tm_min, now.tm_sec);
  } else {
    snprintf(name, sizeof(name), "shot_%lu.bmp", (unsigned long)millis());
  }
  char path[80];
  snprintf(path, sizeof(path), "%s/%s", SETTINGS_DIR, name);
  if (saveCanvasBmp(path)) {
    Serial.printf("画面保存: %s\n", path);
    showMessage(ui->saved, name, SCR_MAIN);
  } else {
    showMessage(langEn ? "Capture failed" : "保存できませんでした", "", SCR_MENU);
  }
}

// ============================================================
// Wi-Fi 接続まわり
// ============================================================
bool waitConnectPlain(uint32_t timeoutMs) {
  uint32_t start = millis();
  while (millis() - start < timeoutMs) {
    if (WiFi.status() == WL_CONNECTED) return true;
    delay(250);
  }
  return WiFi.status() == WL_CONNECTED;
}

bool tryConnectPlain(const char* ssid, const char* pass, uint32_t timeoutMs) {
  Serial.printf("Wi-Fi接続試行: %s\n", ssid);
  WiFi.disconnect();
  delay(200);
  WiFi.begin(ssid, pass);
  bool ok = waitConnectPlain(timeoutMs);
  Serial.printf(" -> %s\n", ok ? "OK" : "失敗");
  return ok;
}

// 起動時の接続シーケンス: NVS共有 → SD設定 → config.h の順に試す
bool bootConnect() {
  // 1) Wi-Fiスタックに保存済みの資格情報 (他ファームと共有される層)
  if (!mainShown) drawStatus(langEn ? "Wi-Fi: trying stored credentials..." : "Wi-Fi: 保存済み設定で接続中...");
  WiFi.begin();
  if (waitConnectPlain(8000)) {
    strncpy(settings.ssid, WiFi.SSID().c_str(), sizeof(settings.ssid) - 1);
    Serial.printf("Wi-Fi OK (保存済み): %s\n", settings.ssid);
    return true;
  }
  // 2) SD の自前設定
  if (settings.ssid[0] != '\0') {
    if (!mainShown) drawStatus(langEn ? "Wi-Fi: trying SD settings..." : "Wi-Fi: SDの設定で接続中...");
    if (tryConnectPlain(settings.ssid, settings.password, 12000)) return true;
  }
  // 3) config.h のハードコード (フォールバック)
  if (configHasWifi() && strcmp(WIFI_SSID, settings.ssid) != 0) {
    if (!mainShown) drawStatus(langEn ? "Wi-Fi: trying config.h..." : "Wi-Fi: config.h の設定で接続中...");
    if (tryConnectPlain(WIFI_SSID, WIFI_PASSWORD, 12000)) {
      strncpy(settings.ssid, WIFI_SSID, sizeof(settings.ssid) - 1);
      strncpy(settings.password, WIFI_PASSWORD, sizeof(settings.password) - 1);
      wifiCredsKnown = true;
      saveSdSettings();  // 次回からは SD/NVS から読めるようにしておく
      return true;
    }
  }
  return false;
}

// ============================================================
// 天気取得の裏タスク化 (時計やタッチを止めないため)
// 取得は専用タスクで行い、結果は受け渡し用バッファ (st*) に置く。
// メインループが完了を見て表示用データへ反映する。
// ============================================================
Weather stWeather, stWeather2;
Forecast stFc, stFc2;
char stError[64] = "";
volatile bool fetchBusy = false;
volatile bool fetchDone = false;
volatile bool fetchOk = false;
bool pendingFetch = false;    // 通常画面にいるときに取得したい
bool pendingOverlay = false;  // その取得でオーバーレイも出す
bool overlayShown = false;
float taskLat = 0, taskLon = 0, taskLat2 = 0, taskLon2 = 0;
bool taskDual = false;
TaskHandle_t fetchTaskHandle = nullptr;

void fetchTask(void* arg) {
  (void)arg;
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    // 切れていたら裏で再接続する (メインループは止めない)
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.begin();
      if (!waitConnectPlain(8000) && settings.ssid[0] != '\0') {
        tryConnectPlain(settings.ssid, settings.password, 12000);
      }
    }
    bool ok = false;
    if (WiFi.status() == WL_CONNECTED) {
      ok = fetchWeatherFor(taskLat, taskLon, stWeather, stFc, stError, sizeof(stError));
      if (ok && taskDual) {
        char e2[64];
        // 第2地点の失敗は全体の失敗にしない (stWeather2.ok で判断する)
        fetchWeatherFor(taskLat2, taskLon2, stWeather2, stFc2, e2, sizeof(e2));
      }
    } else {
      strncpy(stError, "Wi-Fi not connected", sizeof(stError) - 1);
      stError[sizeof(stError) - 1] = '\0';
    }
    fetchOk = ok;
    fetchDone = true;
  }
}

// 取得を依頼する。withOverlay=true なら読み込み中表示も出す
// (起動時・地点変更時だけ。定期取得では出さない)。
void requestFetch(bool withOverlay) {
  if (withOverlay && screen == SCR_MAIN) {
    drawLoadingOverlay();
    overlayShown = true;
  }
  if (fetchBusy || fetchTaskHandle == nullptr) {
    // 実行中なら、終わった直後に取り直すよう印を付ける
    pendingFetch = true;
    if (withOverlay) pendingOverlay = true;
    return;
  }
  taskLat = settings.lat;
  taskLon = settings.lon;
  taskLat2 = settings.lat2;
  taskLon2 = settings.lon2;
  taskDual = dualActive();
  stWeather.ok = false;
  stWeather2.ok = false;
  fetchDone = false;
  fetchBusy = true;
  xTaskNotifyGive(fetchTaskHandle);
}

// 取得完了をメインループ側で反映する
void applyFetchResult() {
  fetchDone = false;
  fetchBusy = false;
  if (fetchOk) {
    weather = stWeather;
    fc = stFc;
    weather2 = stWeather2;
    fc2 = stFc2;
    showingCache = false;
    lastWeatherError[0] = '\0';
    saveWeatherCache();
    syncRtcFromSystem();
  } else {
    strncpy(lastWeatherError, stError, sizeof(lastWeatherError) - 1);
    lastWeatherError[sizeof(lastWeatherError) - 1] = '\0';
  }
  lastWeatherFetch = millis();
  overlayShown = false;
  if (screen == SCR_MAIN) drawScreen();
}

void enterMain(bool withOverlay = false) {
  screen = SCR_MAIN;
  if (WiFi.status() == WL_CONNECTED) {
    if (!ntpConfigured) {
      configTzTime(settings.tz, "ntp.nict.jp", "time.google.com", "pool.ntp.org");
      ntpConfigured = true;
      struct tm t;
      getLocalTime(&t);  // 同期待ち (最大5秒)
      syncRtcFromSystem();
    }
    drawScreen();
    requestFetch(withOverlay);  // 取得は裏タスクに任せる
  } else {
    drawScreen();
  }
}

// ============================================================
// Wi-Fi 一覧画面
// ============================================================
struct ApEntry {
  char ssid[33];
  int32_t rssi;
  wifi_auth_mode_t auth;
};
ApEntry apList[40];
int apCount = 0;
int wifiPage = 0;
const int AP_ROWS = 8, AP_ROW_Y = 100, AP_ROW_H = 58;
const int APBTN_Y = 600, APBTN_H = 80;

void drawWifiList() {
  screen = SCR_WIFI_LIST;
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setCursor(40, 28);
  out->printf("%s (%d)", ui->wifiList, apCount);

  out->setFont(&fonts::lgfxJapanGothic_24);
  if (apCount == 0) {
    out->setCursor(60, 200);
    out->println(ui->noNetwork);
  }
  char cur[33] = "";
  if (WiFi.status() == WL_CONNECTED) strncpy(cur, WiFi.SSID().c_str(), sizeof(cur) - 1);

  // SSID は任意の文字列なので、行の描画は従来フォントに戻す
  out->setFont(&fonts::lgfxJapanGothic_36);
  for (int i = 0; i < AP_ROWS; i++) {
    int idx = wifiPage * AP_ROWS + i;
    if (idx >= apCount) break;
    int y = AP_ROW_Y + i * AP_ROW_H;
    bool isCur = (cur[0] != '\0' && strcmp(cur, apList[idx].ssid) == 0);
    if (isCur) {
      // 選択中は色でなく明暗 + 白枠 + 左マーカーで示す (モノクロ基調)
      out->fillRoundRect(36, y, 1208, AP_ROW_H - 6, 8, out->color565(228, 228, 225));
      out->drawRoundRect(36, y, 1208, AP_ROW_H - 6, 8, out->color565(60, 60, 60));
      out->fillRect(36, y + 8, 6, AP_ROW_H - 22, out->color565(60, 60, 60));
    } else {
      out->drawRoundRect(36, y, 1208, AP_ROW_H - 6, 8, out->color565(200, 200, 198));
    }
    out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
    out->setCursor(60, y + 14);
    out->printf("%s", apList[idx].ssid);
    char right[48];
    snprintf(right, sizeof(right), "%d dBm%s", (int)apList[idx].rssi,
             apList[idx].auth == WIFI_AUTH_OPEN ? "" : ui->locked);
    out->setTextDatum(top_right);
    out->drawString(right, 1220, y + 14);
    out->setTextDatum(top_left);
  }

  drawButton(40, APBTN_Y, 270, APBTN_H, ui->rescan);
  drawButton(326, APBTN_Y, 330, APBTN_H, ui->manualSsid);
  drawButton(672, APBTN_Y, 90, APBTN_H, "▲");
  drawButton(778, APBTN_Y, 90, APBTN_H, "▼");
  drawIconButton(884, APBTN_Y, 356, APBTN_H, ui->back, BICON_BACK);
  present();
}

void scanAndShowWifiList() {
  screen = SCR_WIFI_LIST;
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setCursor(40, 28);
  out->println(ui->scanning);
  present();

  int n = WiFi.scanNetworks();
  apCount = 0;
  if (n > 0) {
    for (int i = 0; i < n && apCount < 40; i++) {
      String s = WiFi.SSID(i);
      if (s.length() == 0) continue;  // 隠しSSIDは一覧に出さない
      int32_t rssi = WiFi.RSSI(i);
      wifi_auth_mode_t auth = WiFi.encryptionType(i);
      int found = -1;
      for (int j = 0; j < apCount; j++) {
        if (strcmp(apList[j].ssid, s.c_str()) == 0) { found = j; break; }
      }
      if (found >= 0) {
        if (rssi > apList[found].rssi) {
          apList[found].rssi = rssi;
          apList[found].auth = auth;
        }
      } else {
        strncpy(apList[apCount].ssid, s.c_str(), 32);
        apList[apCount].ssid[32] = '\0';
        apList[apCount].rssi = rssi;
        apList[apCount].auth = auth;
        apCount++;
      }
    }
    // 電波の強い順に並べ替え (単純なバブルソートで十分)
    for (int i = 0; i < apCount - 1; i++) {
      for (int j = i + 1; j < apCount; j++) {
        if (apList[j].rssi > apList[i].rssi) {
          ApEntry tmp = apList[i];
          apList[i] = apList[j];
          apList[j] = tmp;
        }
      }
    }
  }
  Serial.printf("Wi-Fiスキャン: %d件\n", apCount);
  wifiPage = 0;
  drawWifiList();
}

// ============================================================
// 画面キーボード (パスワード / SSID 入力)
// ============================================================
enum InputPurpose { INP_SSID, INP_PASSWORD };
InputPurpose inputPurpose = INP_PASSWORD;
char targetSsid[33] = "";
char editBuf[65] = "";
bool kbSymbols = false;
bool kbShift = false;
bool showText = false;

enum KeyAction { KA_CHAR, KA_SHIFT, KA_MODE, KA_SPACE, KA_BK, KA_CANCEL, KA_OK, KA_NONE };
struct KeyDef {
  int x, y, w, h;
  KeyAction action;
  char ch;
  char label[16];
};
KeyDef keys[64];
int keyCount = 0;

const char* KB_ROWS_LETTERS[4] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
const char* KB_ROWS_SYMBOLS[4] = {"1234567890", "!@#$%^&*()", "-_=+[]{};'", "\".,<>/?\\|`~"};

void addKey(int x, int y, int w, int h, KeyAction action, char ch, const char* label) {
  if (keyCount >= 64) return;
  KeyDef& k = keys[keyCount++];
  k.x = x; k.y = y; k.w = w; k.h = h; k.action = action; k.ch = ch;
  strncpy(k.label, label, sizeof(k.label) - 1);
  k.label[sizeof(k.label) - 1] = '\0';
}

void buildKeys() {
  keyCount = 0;
  const char** rows = kbSymbols ? KB_ROWS_SYMBOLS : KB_ROWS_LETTERS;
  int y = 196;
  for (int r = 0; r < 4; r++) {
    int n = strlen(rows[r]);
    int kw = (1248 - (n - 1) * 8) / n;
    int x = 16;
    for (int i = 0; i < n; i++) {
      char ch = rows[r][i];
      char disp = ch;
      if (!kbSymbols && kbShift && ch >= 'a' && ch <= 'z') disp = ch - 'a' + 'A';
      char label[2] = {disp, '\0'};
      addKey(x, y, kw, 100, KA_CHAR, disp, label);
      x += kw + 8;
    }
    y += 108;
  }
  // 最下段: 機能キー (y=628, h=76)
  const int fw[6] = {200, 140, 368, 140, 150, 210};
  const KeyAction fa[6] = {KA_MODE, KA_SHIFT, KA_SPACE, KA_BK, KA_CANCEL, KA_OK};
  const char* fl[6] = {kbSymbols ? ui->kbAbc : ui->kbSymbols, ui->shift, ui->space,
                       ui->del, ui->cancel, ui->ok};
  int x = 16;
  for (int i = 0; i < 6; i++) {
    KeyAction a = fa[i];
    if (kbSymbols && a == KA_SHIFT) a = KA_NONE;  // 記号モードでは Shift 無効
    addKey(x, 628, fw[i], 76, a, '\0', fl[i]);
    x += fw[i] + 8;
  }
}

void drawInputField() {
  out->fillRect(41, 105, 1018, 62, out->color565(242, 242, 240));
  out->drawRect(40, 104, 1020, 64, out->color565(185, 185, 182));
  char disp[65];
  int len = strlen(editBuf);
  if (inputPurpose == INP_PASSWORD && !showText) {
    for (int i = 0; i < len; i++) disp[i] = '*';
    disp[len] = '\0';
  } else {
    strncpy(disp, editBuf, sizeof(disp) - 1);
    disp[sizeof(disp) - 1] = '\0';
  }
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  out->setFont(&fonts::lgfxJapanGothic_36);
  out->setCursor(56, 118);
  out->print(disp);
  present();
}

void drawInputScreen() {
  screen = SCR_INPUT;
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setCursor(40, 20);
  out->println(inputPurpose == INP_PASSWORD ? ui->passwordInput : ui->ssidInput);
  if (inputPurpose == INP_PASSWORD) {
    out->setFont(&fonts::lgfxJapanGothic_24);
    out->setCursor(40, 66);
    out->printf("SSID: %s", targetSsid);
  }
  drawInputField();
  if (inputPurpose == INP_PASSWORD) {
    drawButton(1076, 104, 164, 64, showText ? ui->hidePass : ui->showPass);
  }
  // キーボード
  for (int i = 0; i < keyCount; i++) {
    KeyDef& k = keys[i];
    bool hl = (k.action == KA_SHIFT && kbShift);
    bool dim = (k.action == KA_NONE);
    uint16_t fill = hl ? out->color565(215, 215, 212) : out->color565(242, 242, 240);
    out->fillRoundRect(k.x, k.y, k.w, k.h, 8, fill);
    uint16_t border = dim ? out->color565(200, 200, 198)
                           : (hl ? out->color565(60, 60, 60) : out->color565(185, 185, 182));
    out->drawRoundRect(k.x, k.y, k.w, k.h, 8, border);
    out->setTextColor(dim ? out->color565(170, 170, 168) : out->color565(51, 51, 51));
    out->setFont(k.action == KA_CHAR ? &fonts::lgfxJapanGothic_36 : &fonts::lgfxJapanGothic_24);
    out->setTextDatum(middle_center);
    out->drawString(k.label, k.x + k.w / 2, k.y + k.h / 2);
    out->setTextDatum(top_left);
  }
  present();
}

void startInput(InputPurpose purpose, const char* ssid) {
  inputPurpose = purpose;
  if (ssid) strncpy(targetSsid, ssid, sizeof(targetSsid) - 1);
  editBuf[0] = '\0';
  kbSymbols = false;
  kbShift = false;
  showText = false;
  buildKeys();
  drawInputScreen();
}

// 接続中アニメーション付きで接続を試し、結果画面まで出す
void startConnectUi(const char* ssid, const char* pass) {
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setCursor(40, 200);
  out->println(ui->connecting);
  out->setFont(&fonts::lgfxJapanGothic_24);
  out->setCursor(40, 260);
  out->printf("SSID: %s", ssid);
  present();

  WiFi.disconnect();
  delay(200);
  WiFi.begin(ssid, pass);
  bool ok = false;
  uint32_t start = millis();
  int dots = 0;
  while (millis() - start < 15000) {
    if (WiFi.status() == WL_CONNECTED) { ok = true; break; }
    out->fillRect(40, 330, 300, 50, TFT_WHITE);
    out->setFont(&fonts::lgfxJapanGothic_36);
    out->setCursor(40, 330);
    for (int i = 0; i < dots; i++) out->print(".");
    present();
    dots = (dots + 1) % 4;
    delay(400);
  }

  if (ok) {
    strncpy(settings.ssid, ssid, sizeof(settings.ssid) - 1);
    strncpy(settings.password, pass, sizeof(settings.password) - 1);
    wifiCredsKnown = true;
    saveSdSettings();
    char line[64];
    snprintf(line, sizeof(line), "SSID: %s", ssid);
    showMessage(ui->connected, line, SCR_MAIN);
  } else {
    showMessage(ui->connectFailed, ui->checkPassword, SCR_INPUT);
  }
}

void handleInputTouch(int x, int y) {
  if (inputPurpose == INP_PASSWORD && inRect(x, y, 1076, 104, 164, 64)) {
    showText = !showText;
    drawInputScreen();
    return;
  }
  int maxLen = (inputPurpose == INP_SSID) ? 32 : 63;
  int len = strlen(editBuf);
  for (int i = 0; i < keyCount; i++) {
    KeyDef& k = keys[i];
    if (!inRect(x, y, k.x, k.y, k.w, k.h)) continue;
    switch (k.action) {
      case KA_CHAR:
        if (len < maxLen) {
          editBuf[len] = k.ch;
          editBuf[len + 1] = '\0';
          drawInputField();
        }
        break;
      case KA_SPACE:
        if (len < maxLen) {
          editBuf[len] = ' ';
          editBuf[len + 1] = '\0';
          drawInputField();
        }
        break;
      case KA_BK:
        if (len > 0) {
          editBuf[len - 1] = '\0';
          drawInputField();
        }
        break;
      case KA_SHIFT:
        kbShift = !kbShift;
        buildKeys();
        drawInputScreen();
        break;
      case KA_MODE:
        kbSymbols = !kbSymbols;
        buildKeys();
        drawInputScreen();
        break;
      case KA_CANCEL:
        screen = SCR_WIFI_LIST;
        drawWifiList();
        break;
      case KA_OK:
        if (inputPurpose == INP_SSID) {
          if (len == 0) return;
          strncpy(targetSsid, editBuf, sizeof(targetSsid) - 1);
          startInput(INP_PASSWORD, targetSsid);
        } else {
          startConnectUi(targetSsid, editBuf);
        }
        break;
      default:
        break;
    }
    return;
  }
}

// ============================================================
// 都市選択画面
// ============================================================
int cityPage = 0;
// リスト画面共通の3列グリッド (都道府県・市区町村・主要都市)
const int GRID_COLS = 3, GRID_ROWS = 8, GRID_PER = GRID_COLS * GRID_ROWS;
const int GRID_Y = 92, GRID_H = 66, GRID_W = 386;
const int GRID_X[3] = {36, 444, 852};

void gridCell(int k, int& x, int& y) {
  x = GRID_X[k % GRID_COLS];
  y = GRID_Y + (k / GRID_COLS) * GRID_H;
}

void drawCellHighlight(int x, int y) {
  out->fillRoundRect(x, y, GRID_W, GRID_H - 8, 8, out->color565(228, 228, 225));
  out->drawRoundRect(x, y, GRID_W, GRID_H - 8, 8, out->color565(60, 60, 60));
  out->fillRect(x, y + 8, 6, GRID_H - 24, out->color565(60, 60, 60));
}

void drawListFooter(int page, int pages) {
  char pg[16];
  snprintf(pg, sizeof(pg), "%d/%d", page + 1, pages);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  out->setFont(&fonts::lgfxJapanGothic_24);
  out->setTextDatum(middle_center);
  out->drawString(pg, 640, 668);
  out->setTextDatum(top_left);
  drawButton(40, 632, 200, 72, "▲");
  drawButton(260, 632, 200, 72, "▼");
  drawIconButton(1040, 632, 200, 72, ui->back, BICON_BACK);
}

void drawCityList() {
  screen = SCR_CITY_LIST;
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setCursor(40, 24);
  out->println(ui->selectCity);

  for (int k = 0; k < GRID_PER; k++) {
    int idx = cityPage * GRID_PER + k;
    if (idx >= CITY_COUNT) break;
    int x, y;
    gridCell(k, x, y);
    bool isCur = (strcmp(settings.placeName, CITIES[idx].ja) == 0 ||
                  strcmp(settings.placeName, CITIES[idx].en) == 0);
    if (isCur) drawCellHighlight(x, y);
    out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
    setUiFont();
    out->setCursor(x + 16, y + 11);
    out->print(cityName(CITIES[idx]));
  }

  drawListFooter(cityPage, (CITY_COUNT + GRID_PER - 1) / GRID_PER);
  present();
}

bool cityForPlace2 = false;  // 都市選択の対象が第2地点か (都市設定の入口で切り替える)

void applyPlace(const char* name, float lat, float lon, const char* tz = "JST-9") {
  if (cityForPlace2) {
    // 第2地点として保存する (時計のタイムゾーンは変えない)
    strncpy(settings.place2Name, name, sizeof(settings.place2Name) - 1);
    settings.place2Name[sizeof(settings.place2Name) - 1] = '\0';
    settings.lat2 = lat;
    settings.lon2 = lon;
    strncpy(settings.tz2, tz, sizeof(settings.tz2) - 1);
    settings.tz2[sizeof(settings.tz2) - 1] = '\0';
    saveSdSettings();
    weather2.ok = false;  // 古い第2地点の天気は使わない
    pendingFetch = true;  // 通常画面に戻ったら裏で取り直す
    // 第2地点にフォーカス中なら、時計の TZ も新しい地点に追随させる
    if (focusSecond && ntpConfigured) {
      configTzTime(settings.tz2, "ntp.nict.jp", "time.google.com", "pool.ntp.org");
    }
    cityForPlace2 = false;
    Serial.printf("第2地点を変更: %s (%.4f, %.4f) TZ=%s\n", settings.place2Name, lat, lon, settings.tz2);
    showMessage(ui->saved, settings.place2Name, SCR_MENU);
    return;
  }
  strncpy(settings.placeName, name, sizeof(settings.placeName) - 1);
  settings.placeName[sizeof(settings.placeName) - 1] = '\0';
  settings.lat = lat;
  settings.lon = lon;
  strncpy(settings.tz, tz, sizeof(settings.tz) - 1);
  settings.tz[sizeof(settings.tz) - 1] = '\0';
  saveSdSettings();
  // タイムゾーンが変わったら、時計の表示もすぐ切り替える
  // (第2地点にフォーカス中のときは、時計はそちらの TZ のまま)
  if (ntpConfigured && !focusSecond) {
    configTzTime(settings.tz, "ntp.nict.jp", "time.google.com", "pool.ntp.org");
  }
  weather.ok = false;  // 次のメイン画面で取り直す
  showingCache = false;
  pendingFetch = true;    // 通常画面に戻ったら裏で取り直し、
  pendingOverlay = true;  // 地点変更なので読み込み中表示も出す
  showMessage(ui->saved, settings.placeName, SCR_MENU);
}

void selectCity(int idx) {
  applyPlace(cityName(CITIES[idx]), CITIES[idx].lat, CITIES[idx].lon);
}

void selectTown(int idx) {
  applyPlace(TOWNS_JP[idx].name, TOWNS_JP[idx].lat, TOWNS_JP[idx].lon);
}

// 都市選択の入口: 主要都市 / 都道府県から探す / 海外の都市。
// 第1地点・第2地点で共用し、戻る先はどちらも設定メニュー
const int CITYMODE_Y[4] = {120, 235, 350, 465};

void drawCityMode() {
  screen = SCR_CITY_MODE;
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setCursor(48, 40);
  out->println(cityForPlace2 ? (langEn ? "Select second place" : "第2地点を選択")
                             : ui->selectCity);
  drawIconButton(MENU_X, CITYMODE_Y[0], MENU_W, MENU_H, ui->majorCities, BICON_JAPAN);
  drawIconButton(MENU_X, CITYMODE_Y[1], MENU_W, MENU_H, ui->byPrefecture, BICON_JAPAN);
  drawIconButton(MENU_X, CITYMODE_Y[2], MENU_W, MENU_H, ui->worldCities, BICON_GLOBE);
  drawIconButton(MENU_X, CITYMODE_Y[3], MENU_W, MENU_H, ui->back, BICON_BACK);
  present();
}

// 都道府県リスト (47件)
int prefPage = 0;

void drawPrefList() {
  screen = SCR_PREF_LIST;
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setCursor(40, 24);
  out->println(ui->selectPrefecture);

  for (int k = 0; k < GRID_PER; k++) {
    int idx = prefPage * GRID_PER + k;
    if (idx >= 47) break;
    int x, y;
    gridCell(k, x, y);
    out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
    setUiFont();
    out->setCursor(x + 16, y + 11);
    out->print(PREFS_JP[idx].name);
  }

  drawListFooter(prefPage, (47 + GRID_PER - 1) / GRID_PER);
  present();
}

// 市区町村リスト (選択中の都道府県ぶん)
int selPref = 0;
int townPage = 0;

void drawTownList() {
  screen = SCR_TOWN_LIST;
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setCursor(40, 24);
  out->println(PREFS_JP[selPref].name);

  int start = PREFS_JP[selPref].start;
  int count = PREFS_JP[selPref].count;
  for (int k = 0; k < GRID_PER; k++) {
    int li = townPage * GRID_PER + k;
    if (li >= count) break;
    const TownEntry& t = TOWNS_JP[start + li];
    int x, y;
    gridCell(k, x, y);
    bool isCur = (strcmp(settings.placeName, t.name) == 0);
    if (isCur) drawCellHighlight(x, y);
    out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
    setUiFont();
    out->setCursor(x + 16, y + 11);
    out->print(t.name);
  }

  drawListFooter(townPage, (count + GRID_PER - 1) / GRID_PER);
  present();
}

// グリッドのセルに英語名を描く (実測幅で VLW を縮小して収める)
void printGridName(const char* name, int x, int y) {
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setTextSize(1.0f);
  int w = out->textWidth(name);
  if (w <= 366) {
    out->setCursor(x + 16, y + 11);
  } else if (w * 3 / 4 <= 366) {
    out->setTextSize(0.75f);
    out->setCursor(x + 16, y + 15);
  } else {
    out->setTextSize(0.6f);
    out->setCursor(x + 16, y + 18);
  }
  out->print(name);
  out->setTextSize(1.0f);
}

// 国リスト (海外の都市の1階層目)
int countryPage = 0;

void drawCountryList() {
  screen = SCR_COUNTRY_LIST;
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setCursor(40, 24);
  out->println(ui->selectCountry);

  for (int k = 0; k < GRID_PER; k++) {
    int idx = countryPage * GRID_PER + k;
    if (idx >= WORLD_COUNTRY_COUNT) break;
    int x, y;
    gridCell(k, x, y);
    printGridName(WORLD_COUNTRIES[idx].name, x, y);
  }

  drawListFooter(countryPage, (WORLD_COUNTRY_COUNT + GRID_PER - 1) / GRID_PER);
  present();
}

// 海外の都市リスト (選択中の国ぶん、人口順)
int selCountry = 0;
int worldCityPage = 0;

void drawWorldCityList() {
  screen = SCR_WORLD_CITY_LIST;
  out = &M5.Display;
  out->fillScreen(TFT_WHITE);
  out->setTextColor(out->color565(51, 51, 51), TFT_WHITE);
  setUiFont();
  out->setCursor(40, 24);
  if (langEn) {
    out->println(WORLD_COUNTRIES[selCountry].name);
  } else {
    out->printf("%s の都市\n", WORLD_COUNTRIES[selCountry].name);
  }

  int start = WORLD_COUNTRIES[selCountry].start;
  int count = WORLD_COUNTRIES[selCountry].count;
  for (int k = 0; k < GRID_PER; k++) {
    int li = worldCityPage * GRID_PER + k;
    if (li >= count) break;
    const WorldCity& c = WORLD_CITIES[start + li];
    int x, y;
    gridCell(k, x, y);
    bool isCur = (strcmp(settings.placeName, c.name) == 0 &&
                  fabsf(settings.lat - c.lat) < 0.01f &&
                  fabsf(settings.lon - c.lon) < 0.01f);
    if (isCur) drawCellHighlight(x, y);
    printGridName(c.name, x, y);
  }

  drawListFooter(worldCityPage, (count + GRID_PER - 1) / GRID_PER);
  present();
}

void selectWorldCity(int idx) {
  const WorldCity& c = WORLD_CITIES[idx];
  applyPlace(c.name, c.lat, c.lon, WORLD_TZ[c.tz]);
}

// ============================================================
// タッチ振り分け (設定画面系)
// ============================================================
void handleTouch(int x, int y) {
  switch (screen) {
    case SCR_MENU:
      if (infoBtnX >= 0 &&
          inRect(x, y, infoBtnX, INFO_BTN_Y, infoBtnW, INFO_BTN_H)) {
        // 接続情報の表示/非表示を切り替える (その場限り)
        menuInfoShown = !menuInfoShown;
        drawMenu();
      } else if (sdReady && CAPTURE_BUTTON && inRect(x, y, 1040, 632, 200, 72)) {
        captureScreen();
      } else if (inRect(x, y, MENU_X, MENU_Y[0], MENU_W, MENU_H)) {
        scanAndShowWifiList();
      } else if (inRect(x, y, MENU_X, MENU_Y[1], MENU_W, MENU_H)) {
        cityForPlace2 = false;
        drawCityMode();
      } else if (inRect(x, y, MENU_X, MENU_Y[2], MENU_W, MENU_H)) {
        cityForPlace2 = true;
        drawCityMode();
      } else if (inRect(x, y, MENU_X, MENU_Y[3], MENU_W, MENU_H)) {
        settings.dual = !settings.dual;
        saveSdSettings();
        if (!settings.dual && focusSecond) {
          // 2地点表示を切ったらフォーカスも解除し、時計を第1地点に戻す
          focusSecond = false;
          if (ntpConfigured) {
            configTzTime(settings.tz, "ntp.nict.jp", "time.google.com", "pool.ntp.org");
          } else {
            setenv("TZ", settings.tz, 1);
            tzset();
          }
        }
        if (settings.dual && settings.place2Name[0] == '\0') {
          // オンにしたのに第2地点が未設定なら、そのまま選んでもらう
          cityForPlace2 = true;
          drawCityMode();
        } else {
          if (settings.dual) pendingFetch = true;  // 第2地点のデータを取る
          drawMenu();
        }
      } else if (inRect(x, y, MENU_X, MENU_Y[4], MENU_W, MENU_H)) {
        toggleLanguage();
      } else if (inRect(x, y, 820, 632, 200, 72)) {
        screen = SCR_MAIN;
        drawScreen();
      }
      break;

    case SCR_WIFI_LIST:
      for (int i = 0; i < AP_ROWS; i++) {
        int idx = wifiPage * AP_ROWS + i;
        if (idx >= apCount) break;
        int ry = AP_ROW_Y + i * AP_ROW_H;
        if (inRect(x, y, 36, ry, 1208, AP_ROW_H - 6)) {
          if (apList[idx].auth == WIFI_AUTH_OPEN) {
            startConnectUi(apList[idx].ssid, "");
          } else {
            startInput(INP_PASSWORD, apList[idx].ssid);
          }
          return;
        }
      }
      if (inRect(x, y, 40, APBTN_Y, 270, APBTN_H)) {
        scanAndShowWifiList();
      } else if (inRect(x, y, 326, APBTN_Y, 330, APBTN_H)) {
        startInput(INP_SSID, "");
      } else if (inRect(x, y, 672, APBTN_Y, 90, APBTN_H)) {
        if (wifiPage > 0) { wifiPage--; drawWifiList(); }
      } else if (inRect(x, y, 778, APBTN_Y, 90, APBTN_H)) {
        if ((wifiPage + 1) * AP_ROWS < apCount) { wifiPage++; drawWifiList(); }
      } else if (inRect(x, y, 884, APBTN_Y, 356, APBTN_H)) {
        drawMenu();
      }
      break;

    case SCR_INPUT:
      handleInputTouch(x, y);
      break;

    case SCR_CITY_LIST:
      for (int k = 0; k < GRID_PER; k++) {
        int idx = cityPage * GRID_PER + k;
        if (idx >= CITY_COUNT) break;
        int cx, cy;
        gridCell(k, cx, cy);
        if (inRect(x, y, cx, cy, GRID_W, GRID_H - 8)) {
          selectCity(idx);
          return;
        }
      }
      if (inRect(x, y, 40, 632, 200, 72)) {
        if (cityPage > 0) { cityPage--; drawCityList(); }
      } else if (inRect(x, y, 260, 632, 200, 72)) {
        if ((cityPage + 1) * GRID_PER < CITY_COUNT) { cityPage++; drawCityList(); }
      } else if (inRect(x, y, 1040, 632, 200, 72)) {
        drawCityMode();
      }
      break;

    case SCR_CITY_MODE:
      if (inRect(x, y, MENU_X, CITYMODE_Y[0], MENU_W, MENU_H)) {
        cityPage = 0;
        drawCityList();
      } else if (inRect(x, y, MENU_X, CITYMODE_Y[1], MENU_W, MENU_H)) {
        prefPage = 0;
        drawPrefList();
      } else if (inRect(x, y, MENU_X, CITYMODE_Y[2], MENU_W, MENU_H)) {
        countryPage = 0;
        drawCountryList();
      } else if (inRect(x, y, MENU_X, CITYMODE_Y[3], MENU_W, MENU_H)) {
        cityForPlace2 = false;
        drawMenu();
      }
      break;

    case SCR_COUNTRY_LIST:
      for (int k = 0; k < GRID_PER; k++) {
        int idx = countryPage * GRID_PER + k;
        if (idx >= WORLD_COUNTRY_COUNT) break;
        int cx, cy;
        gridCell(k, cx, cy);
        if (inRect(x, y, cx, cy, GRID_W, GRID_H - 8)) {
          selCountry = idx;
          worldCityPage = 0;
          drawWorldCityList();
          return;
        }
      }
      if (inRect(x, y, 40, 632, 200, 72)) {
        if (countryPage > 0) { countryPage--; drawCountryList(); }
      } else if (inRect(x, y, 260, 632, 200, 72)) {
        if ((countryPage + 1) * GRID_PER < WORLD_COUNTRY_COUNT) { countryPage++; drawCountryList(); }
      } else if (inRect(x, y, 1040, 632, 200, 72)) {
        drawCityMode();
      }
      break;

    case SCR_WORLD_CITY_LIST: {
      int start = WORLD_COUNTRIES[selCountry].start;
      int count = WORLD_COUNTRIES[selCountry].count;
      for (int k = 0; k < GRID_PER; k++) {
        int li = worldCityPage * GRID_PER + k;
        if (li >= count) break;
        int cx, cy;
        gridCell(k, cx, cy);
        if (inRect(x, y, cx, cy, GRID_W, GRID_H - 8)) {
          selectWorldCity(start + li);
          return;
        }
      }
      if (inRect(x, y, 40, 632, 200, 72)) {
        if (worldCityPage > 0) { worldCityPage--; drawWorldCityList(); }
      } else if (inRect(x, y, 260, 632, 200, 72)) {
        if ((worldCityPage + 1) * GRID_PER < count) { worldCityPage++; drawWorldCityList(); }
      } else if (inRect(x, y, 1040, 632, 200, 72)) {
        drawCountryList();
      }
      break;
    }

    case SCR_PREF_LIST:
      for (int k = 0; k < GRID_PER; k++) {
        int idx = prefPage * GRID_PER + k;
        if (idx >= 47) break;
        int cx, cy;
        gridCell(k, cx, cy);
        if (inRect(x, y, cx, cy, GRID_W, GRID_H - 8)) {
          selPref = idx;
          townPage = 0;
          drawTownList();
          return;
        }
      }
      if (inRect(x, y, 40, 632, 200, 72)) {
        if (prefPage > 0) { prefPage--; drawPrefList(); }
      } else if (inRect(x, y, 260, 632, 200, 72)) {
        if ((prefPage + 1) * GRID_PER < 47) { prefPage++; drawPrefList(); }
      } else if (inRect(x, y, 1040, 632, 200, 72)) {
        drawCityMode();
      }
      break;

    case SCR_TOWN_LIST: {
      int start = PREFS_JP[selPref].start;
      int count = PREFS_JP[selPref].count;
      for (int k = 0; k < GRID_PER; k++) {
        int li = townPage * GRID_PER + k;
        if (li >= count) break;
        int cx, cy;
        gridCell(k, cx, cy);
        if (inRect(x, y, cx, cy, GRID_W, GRID_H - 8)) {
          selectTown(start + li);
          return;
        }
      }
      if (inRect(x, y, 40, 632, 200, 72)) {
        if (townPage > 0) { townPage--; drawTownList(); }
      } else if (inRect(x, y, 260, 632, 200, 72)) {
        if ((townPage + 1) * GRID_PER < count) { townPage++; drawTownList(); }
      } else if (inRect(x, y, 1040, 632, 200, 72)) {
        drawPrefList();
      }
      break;
    }

    case SCR_MESSAGE:
      if (inRect(x, y, 490, 470, 300, 84)) {
        Screen next = msgNext;
        if (next == SCR_MAIN) {
          enterMain();
        } else if (next == SCR_MENU) {
          drawMenu();
        } else if (next == SCR_INPUT) {
          startInput(INP_PASSWORD, targetSsid);
        } else if (next == SCR_WIFI_LIST) {
          drawWifiList();
        } else {
          screen = next;
        }
      }
      break;

    default:
      break;
  }
}

// ============================================================
// setup / loop
// ============================================================
void setup() {
  Serial.begin(115200);
  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Display.setRotation(1);  // 横向き 1280x720
  M5.Display.setBrightness(128);

  // オフスクリーンキャンバスを用意 (1280x720x16bit ≒ 1.8MB、PSRAM使用)
  canvas.setColorDepth(16);
  canvasOk = canvas.createSprite(1280, 720);
  Serial.printf("Canvas: %s\n", canvasOk ? "OK" : "FAILED");
  screen = SCR_MAIN;

  drawStatus("Tab5 Weather v0.43.1");

  loadDefaults();
  initSD();
  loadSdSettings();
  applyLang();

  // RTC が生きていれば、Wi-Fi を待たずに時計を正しくする
  applyRtcTime();
  // 前回の天気が今日のものなら、先に画面へ出す (接続はこの後)
  if (loadWeatherCache()) {
    screen = SCR_MAIN;
    drawScreen();
    mainShown = true;
    // キャッシュ画面が出ている間は接続中の表示が出ない (mainShown のため
    // ステータス画面が抑制される) ので、接続が終わるまで先に重ねておく
    drawLoadingOverlay();
  }

  // Wi-Fi (C6) のピンを先に設定し、保存を有効化してから STA 開始
  WiFi.setPins(SDIO2_CLK, SDIO2_CMD, SDIO2_D0, SDIO2_D1, SDIO2_D2, SDIO2_D3, SDIO2_RST);
  WiFi.persistent(true);
  WiFi.mode(WIFI_STA);

  // 天気取得の裏タスクを起動 (依頼があるまで通知待ちで眠る)
  xTaskCreatePinnedToCore(fetchTask, "fetch", 32768, nullptr, 1, &fetchTaskHandle, 0);

  if (bootConnect()) {
    enterMain(true);  // 起動時は読み込み中表示あり
  } else {
    // 初回や接続失敗時は、そのまま設定画面へ
    scanAndShowWifiList();
  }
}

// 表示フォーカスの切り替え (v0.43〜)。設定の第1/第2地点は
// 変えず、保存もしない。「大きく表示する地点」を選ぶだけの操作で、
// 時計のタイムゾーンは表示中の地点に追随する。再起動すると
// 第1地点の表示に戻る (フォーカスは保存しない)
void toggleFocus() {
  if (!dualActive()) return;
  focusSecond = !focusSecond;
  if (ntpConfigured) {
    configTzTime(focusTz(), "ntp.nict.jp", "time.google.com", "pool.ntp.org");
  } else {
    setenv("TZ", focusTz(), 1);
    tzset();
  }
  Serial.printf("表示フォーカス: %s\n",
                focusSecond ? settings.place2Name : settings.placeName);
  lastDrawnMinute = -1;  // 時計もすぐ描き直す
  drawScreen();
}

bool prevTouchDown = false;  // タッチの押し始め検出用 (前回の押下状態)

void loop() {
  M5.update();

  if (M5.Touch.isEnabled()) {
    auto t = M5.Touch.getDetail();
    bool down = t.isPressed();
    bool pressedEdge = down && !prevTouchDown;  // 押し始めだけを拾う
    prevTouchDown = down;
    if (pressedEdge) {
      Serial.printf("タッチ検出: x=%d y=%d screen=%d\n", t.x, t.y, (int)screen);
      if (screen == SCR_MAIN) {
        // 歯車ボタン (判定は表示より少し広めに取る)
        if (inRect(t.x, t.y, GEAR_X - 32, 0, GEAR_W + 32, GEAR_Y + GEAR_H + 20)) {
          drawMenu();
        } else if (dualActive() && (focusSecond ? weather2.ok : weather.ok) &&
                   inRect(t.x, t.y, 912, 84, 328, 264)) {
          // 地点ボックス: タップで表示フォーカスを切り替え (設定は不変)
          toggleFocus();
        }
      } else {
        handleTouch(t.x, t.y);
      }
    }
  }

  if (screen == SCR_MAIN) {
    // 時計の更新: 分が変わったら全画面 (キャンバス)、秒だけなら
    // 秒の領域だけをディスプレイへ直接描く (全転送しないので速い)
    struct tm now;
    if (getLocalTime(&now, 0)) {
      if (now.tm_min != lastDrawnMinute) {
        lastDrawnMinute = now.tm_min;
        lastDrawnSecond = now.tm_sec;
        drawScreen();
      } else if (now.tm_sec != lastDrawnSecond) {
        lastDrawnSecond = now.tm_sec;
        if (secSmooth && M5.Display.loadFont(VLW_SEC)) {
          int sw = M5.Display.textWidth(":00");
          M5.Display.fillRect(secX - 6, secY - 4, sw + 12,
                              VLW_SEC_ASCENT + VLW_SEC_DESCENT + 10, TFT_WHITE);
          M5.Display.setTextColor(M5.Display.color565(51, 51, 51), TFT_WHITE);
          M5.Display.setTextSize(1);
          M5.Display.setCursor(secX, secY);
          M5.Display.printf(":%02d", now.tm_sec);
        } else {
          M5.Display.fillRect(338, 156, 130, 58, TFT_WHITE);
          M5.Display.setTextColor(M5.Display.color565(51, 51, 51), TFT_WHITE);
          M5.Display.setFont(&fonts::lgfxJapanGothic_40);
          M5.Display.setTextSize(1);
          M5.Display.setCursor(344, 164);
          M5.Display.printf(":%02d", now.tm_sec);
        }
      }
    }

    // 裏タスクの取得が終わっていたら反映する
    if (fetchDone) applyFetchResult();

    // 天気の再取得: 設定から戻った直後の分を優先し、あとは定期間隔で
    // (裏タスクが取るので、取得中も時計とタッチは止まらない)
    unsigned long interval = weather.ok ? WEATHER_REFRESH_MS : 30000UL;
    if (!fetchBusy) {
      if (pendingFetch) {
        bool ov = pendingOverlay;
        pendingFetch = false;
        pendingOverlay = false;
        requestFetch(ov);
      } else if (millis() - lastWeatherFetch > interval) {
        requestFetch(false);
      }
    }
    delay(20);  // タッチの取りこぼしを減らすため短めに (秒表示は変化時のみ描画)
  } else {
    delay(30);
  }
}
