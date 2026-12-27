# Third-party software, fonts and data

The firmware of this project is licensed under GPL-3.0 (file `LICENSE`), because it uses GxEPD2, which is GPL-3.0.
The case, the guide and the pictures have their own license, see `LICENSE-HARDWARE`.

## Built into the firmware

| What | Version | License | Where |
|---|---|---|---|
| [GxEPD2](https://github.com/ZinggJM/GxEPD2) by Jean-Marc Zingg | 1.6.9 | GPL-3.0 (from its LICENSE file, the source files have no license note of their own) | display driver |
| [Adafruit GFX Library](https://github.com/adafruit/Adafruit-GFX-Library), Copyright (c) 2012 Adafruit Industries | 1.13.0 | BSD 2-Clause | shapes, picture memory |
| [Adafruit BusIO](https://github.com/adafruit/Adafruit_BusIO), Copyright (c) 2017 Adafruit Industries | 1.17.4 | MIT | needed by Adafruit GFX |
| [U8g2_for_Adafruit_GFX](https://github.com/olikraus/U8g2_for_Adafruit_GFX), Copyright (c) 2018 olikraus | 1.8.0 | BSD 2-Clause, the fonts have their own licenses, see below | text |
| [ArduinoJson](https://arduinojson.org/), Copyright (c) 2014-2025 Benoit Blanchon | 7.4.2 | MIT | JSON |
| [Arduino core for the ESP32](https://github.com/espressif/arduino-esp32) | 2.0.17 | LGPL-2.1 | base system |
| [ESP-IDF](https://github.com/espressif/esp-idf), part of the Arduino core | 4.4.7 | Apache-2.0. Its WiFi libraries come from Espressif as binaries without source code. | base system |

The full license texts are in the folder [`licenses/`](licenses). GxEPD2 uses the same GPL-3.0 text as this project, see [`LICENSE`](LICENSE).

## Fonts

| Font | License | Used for |
|---|---|---|
| Barlow Condensed Medium, Copyright 2017 The Barlow Project Authors | SIL Open Font License 1.1 (`firmware/src/fonts/OFL.txt`) | big digits |
| FreeUniversal Bold (`u8g2_font_fub35_tf`), Copyright (c) Stephen Wilson 2009, SIL International 1994-2008 | SIL Open Font License 1.1 (`firmware/src/fonts/OFL.txt`) | short messages, headlines |
| X11 bitmap fonts by Adobe (`u8g2_font_helvB14_te`, `helvB18_te`, `helvB24_te`) | the notice below | all other text |

> Copyright 1984-1989, 1994 Adobe Systems Incorporated. Copyright 1988, 1994 Digital Equipment Corporation.
>
> Adobe is a trademark of Adobe Systems Incorporated which may be registered in certain jurisdictions. Permission to
> use these trademarks is hereby granted only in association with the images described in this file.
>
> Permission to use, copy, modify, distribute and sell this software and its documentation for any purpose and without
> fee is hereby granted, provided that the above copyright notices appear in all copies and that both those copyright
> notices and this permission notice appear in supporting documentation, and that the names of Adobe Systems and Digital
> Equipment Corporation not be used in advertising or publicity pertaining to distribution of the software without
> specific, written prior permission. Adobe Systems and Digital Equipment Corporation make no representations about the
> suitability of this software for any purpose. It is provided "as is" without express or implied warranty.

Used in the PDF build guide, not in the firmware:

| Font | License |
|---|---|
| Barlow, Copyright 2017 The Barlow Project Authors (https://github.com/jpt/barlow) | SIL Open Font License 1.1 |
| IBM Plex Mono, Copyright © 2017 IBM Corp. with Reserved Font Name "Plex" | SIL Open Font License 1.1 |

The weather symbols are drawn by our own code.

## Data

| What | License |
|---|---|
| Weather and place search by [Open-Meteo.com](https://open-meteo.com/) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The free service is for **non-commercial use only**. We round the values. |
| Root certificates (`firmware/certs/x509_crt_bundle.bin`), Mozilla list of 3 December 2026 as published by the [curl project](https://curl.se/docs/caextract.html). We keep only names and keys. | MPL-2.0 |
| Time zone rules (`firmware/src/core/timezones_data.h`), [IANA time zone database](https://www.iana.org/time-zones) 2026f | public domain |

## Used by the browser flasher, not built in

| What | Version | License |
|---|---|---|
| [ESP Web Tools](https://github.com/esphome/esp-web-tools), loaded from unpkg.com | 10.5.2 | Apache-2.0 |
