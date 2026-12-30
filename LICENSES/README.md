# License texts

| File | Applies to |
|---|---|
| ../LICENSE | KJV Pocket Bible project code |
| OFL-1.1-CrimsonText.txt | Crimson Text font, including upstream copyright |
| OFL-1.1-Inter.txt | Inter font, including upstream copyright |
| Apache-2.0.txt | ESP-IDF (Espressif) |
| LGPL-2.1.txt | Arduino-ESP32 core |
| CC-BY-NC-SA-3.0.txt | Freenove_ESP32_S3_Display examples (pin assignments and display initialization) |

## Relinking and rebuilding (LGPL)

The firmware is linked with the Arduino-ESP32 core, version 2.0.17
(https://github.com/espressif/arduino-esp32/tree/2.0.17), licensed under the
GNU Lesser General Public License 2.1 or later.

The complete source and build files are provided, so users can relink or
rebuild the firmware, including linking it against a modified version of
Arduino-ESP32. Install PlatformIO and run:

    pio run -e fnk0104n
    python3 scripts/package_release.py

platformio.ini and partitions.csv are the build configuration. The firmware
can be flashed over USB as described in FLASHING.md; there is no secure-boot
or signature lock.

Source: https://github.com/TheSurvivalSummit/kjv-pocket-bible

