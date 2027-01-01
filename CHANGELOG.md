# Changelog

All versions of KJV Pocket Bible are for the same hardware.

> **⚠️ This firmware works ONLY on the Freenove FNK0104N 3.5-inch ESP32-S3 board. It will not work on other boards or displays, including the Freenove 4-inch FNK0104S.**

## 1.1.10 (2026-12-31)

### Power Off
- **Power Off** is available from the **Off** button on Home, or from **Settings > Power Options > Power Off**.
- A confirmation screen appears before the device turns off.
- After you confirm, the device saves your reading place and shows "Bible is off. Press RESET to turn on."
- The device enters deep sleep. Press **RESET** to turn it back on, and it resumes where you left off.
- The battery still drains slowly while the device is off, so unplug the battery for long storage.

### Other fixes
- The periodic memory card check now waits until touch release handling is finished, so a slow memory card does not cause a single tap to be counted twice.

## 1.1.9 — 2026-12-30

- Fixed screen flashing and unexpected screen shutoffs that could happen while holding a finger on the display.
- Taps respond as soon as you lift your finger.
- Improved touch handling so one tap is not counted twice, while two quick taps still register.
- Added more screen and touch details to the reset log on the memory card for troubleshooting.

## Earlier 1.1.x releases

- Added firmware updates from the memory card.
- Improved memory card detection and added an easy-to-read message when a card needs to be formatted as FAT32.
- Fixed screen dimming and sleep behavior.
