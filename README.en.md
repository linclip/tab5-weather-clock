# Tab5 Weather Clock

[日本語](README.md) | English

A dual-place weather clock for the M5Stack Tab5.

![Screenshot](docs/screenshot-en.jpg)

*Sydney (Clear, 22°C) in focus, with Tokyo (Light rain, 7°C) in the box*

![Device photo](docs/photo-device.jpg)

*Running on the real device (Japanese UI)*

On a clean white screen, it shows a large clock together with the weather of two places. All settings are done on the Tab5 itself, and are stored on a microSD card.

## Features

- **Large clock**: NTP-synced time with seconds, drawn in a smooth font, with date and weekday. For places in Japan, the holiday name is shown as well
- **Current weather and today's details**: temperature, conditions, high/low, precipitation probability, humidity, wind speed
- **Tomorrow's weather**: focuses on daytime conditions, with a time-of-day note when the day's notable weather happens early or late (e.g. "rain late at night")
- **3-hour forecast grid**: 8 slots each for today and tomorrow
- **Rain-on-the-way band**: a notice strip appears when rain, snow or thunder is about to start
- **7-day forecast** along the bottom
- **Two places at once**: your home place (Place 1) and another place you care about (Place 2), including its local time. Tap the box to switch which place is shown large — the settings themselves are never swapped, and the clock's time zone follows the place in focus
- **Place picker**: all 1,739 Japanese municipalities (browse by prefecture) plus 12,467 cities worldwide. Overseas cities are shown in their local time, with daylight saving handled automatically
- **Japanese / English UI**, switchable in the settings
- **On-device settings**: Wi-Fi, places and language are all set from the touch screen and saved to the microSD card (`/tab5-weather/config.json`)
- Weather data comes from Open-Meteo (no API key), refreshed every 10 minutes in the background, so the seconds display and touch never stall

## Requirements

- M5Stack Tab5
- microSD card (for settings and cache)
- 2.4 GHz Wi-Fi

## Flashing

### M5Burner

Flash it with M5Burner: search for "Tab5 Weather Clock" in the firmware list.

### Building from source (PlatformIO)

1. Open this folder in VS Code with PlatformIO (no need to create a project; opening the folder is enough)
2. Only if you want to change the initial defaults: copy `include/config.h.example` to `include/config.h` and edit the Wi-Fi and place values. Normally this is not needed — entering them on the device after flashing is easier
3. Connect the Tab5 with a data-capable USB-C cable (if upload fails, hold the power button to enter download mode and retry)
4. Build with ✓ (Build) and flash with → (Upload) in the VS Code status bar, or run `pio run` / `pio run -t upload`
5. The first build takes several minutes (platform and library downloads). Later builds are incremental and fast

The built `.pio/build/m5stack-tab5/firmware.bin` can also be launched from an SD card with the M5Stack Launcher.

## Usage

- If Wi-Fi is not connected at first boot, the settings screen opens automatically — pick your SSID and enter the password
- Tap the gear icon (top right) for settings: Wi-Fi / Place 1 / Place 2 / Dual display on-off / Language
- Places are picked from "Major cities in Japan", "Browse by prefecture", or "World cities"
- From the second boot on, the previous weather appears immediately and is replaced by fresh data shortly after

## Project layout

```
tab5-weather-clock/
  platformio.ini       Board and library settings
  include/
    config.h.example   Sample settings (copy to config.h to use)
    cities_jp.h        1,739 Japanese municipalities: names + coordinates (generated)
    cities_world.h     12,467 world cities: names + coordinates + time zones (generated)
    font_vlw.h         VLW font data for the clock and temperatures (generated)
    font_vlw_ui.h      VLW font data for the settings screens (generated)
  src/
    main.cpp           The firmware itself
  tools/
    gen_cities.py / gen_cities_world.py / gen_vlw.py / gen_vlw_ui.py
                       Generators for the headers above
  SPEC.md              Screen specifications and design decisions (Japanese)
```

## Troubleshooting

| Symptom | What to check |
|---|---|
| `Failed to install Python dependencies into penv` (exit code: 2) | A common mid-setup failure of pioarduino 55.x. 1) Just build again — the second run often completes the setup. 2) If it persists, close VS Code, delete `.platformio/platforms/espressif32` and `.platformio/packages/tool-esp_install`, reopen and rebuild. 3) Otherwise run `pio run -v` in the PlatformIO terminal and look at the lines just before it stops. Retrying later can also help. Do not casually raise the platform version in platformio.ini (55.03.35) |
| Blank white/black screen | platformio.ini pins M5Unified ^0.2.17 / M5GFX ^0.2.22. Delete the `.pio` folder and rebuild |
| Stuck on Wi-Fi failure | SSID/password typos; make sure it is a 2.4 GHz network |
| Upload cannot find the port | Cable may be charge-only; enter download mode; another app may hold the port |
| Lots of build errors | Delete the `.pio` folder and run `pio run` again |
| `command 'platformio-ide.build' not found` | A VS Code-side issue. 1) Is this folder itself open? 2) Is the PlatformIO IDE extension enabled? 3) Run `Developer: Reload Window` and wait a few minutes for first-time setup. 4) `pio run` in a terminal also works |
| `The program size ... is greater than maximum allowed (1310720 bytes)` | The partition table setting is missing. platformio.ini needs `board_build.partitions = default_16MB.csv` (already set in this repository) |
| `unrecognized command-line option '-mlongcalls'` | Platform/library version mismatch. Use this repository's platformio.ini (pioarduino 55.03.35 + M5Unified/M5GFX 0.2.x), delete `.pio`, and rebuild |

## Notes

- Never publish a real `config.h` containing your Wi-Fi password. This repository ships only the `config.h.example` sample, and `config.h` is excluded via `.gitignore`.
- The HTTPS weather fetch uses simplified certificate verification (see the comment in main.cpp).

## License and credits

- The software (code) is released under the MIT License — see `LICENSE` in the repository root.
- Fonts: the glyph data in `include/font_vlw.h` / `include/font_vlw_ui.h` is extracted from Noto Sans CJK JP (Copyright 2014-2021 Adobe) and is distributed under the SIL Open Font License 1.1 — see `LICENSE-NotoSansCJK.txt`.
- Japanese place data (`include/cities_jp.h`): Geolonia address data (CC BY 4.0), derived from the Ministry of Land, Infrastructure, Transport and Tourism "Positional Reference Information".
- World place data (`include/cities_world.h`): GeoNames (CC BY 4.0, https://www.geonames.org/).
- Weather data: Open-Meteo (https://open-meteo.com/).
