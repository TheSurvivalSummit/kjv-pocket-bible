# KJV Pocket Bible

> **⚠️ This firmware works ONLY on the Freenove FNK0104N 3.5-inch ESP32-S3 board. It will not work on other boards or displays, including the Freenove 4-inch FNK0104S.**

KJV Pocket Bible is a free, open-source handheld reader for the original King James Version of the Bible, and only the King James Version. We made it for church: the buttons are big and easy to press, the screen is easy to read, and the device makes no sound at all. It works completely offline, with no account, no notifications, and no ads.

> *"Not trying to make money off of God's word."* — Jesse Wilbur, The Survival Summit

**KJV Pocket Bible is free forever.** Build one, give one away, or make a set for your church.

*[Photo placeholder: a photo of the finished KJV Pocket Bible device will go here.]*

<img src="docs/images/home.png" alt="KJV Pocket Bible home screen" width="240"> <img src="docs/images/reading.png" alt="Reading John 3:16" width="240">

*Screenshots from the desktop simulator.*

## Features

- **The complete King James Bible (1769 Oxford text):** 66 books, 1,189 chapters, and 31,102 verses, with no commentary or other translations. Keeps the traditional italics for supplied words and offers optional red letters for the words of Christ.
- **Made for everyone in church:** large, clearly labeled buttons, with Home and Back always easy to find.
- **Completely silent:** the speaker stays off from startup, and the indicator light stays off too.
- **Quick to find a verse:** tap through books, chapters, and verses, or type a reference like `jn 3 16`. The verse you jump to is highlighted.
- **Comfortable reading:** four text sizes; Day, Sepia, and Night themes; adjustable brightness; portrait or landscape view. The screen dims and sleeps when idle.
- **Offline search:** find words or exact phrases across the whole Bible.
- **Your own reading tools:** bookmarks, four colors of highlights, verse notes, and a one-year reading plan, saved on the memory card.
- **Simple updates:** install newer firmware directly from the memory card.
- **Power Off:** tap the **Off** button on Home, or go to **Settings > Power Options > Power Off**.
  - A confirmation screen appears first, so you can cancel or confirm.
  - When you confirm, the device saves your reading place and shows "Bible is off. Press RESET to turn on."
  - The device then enters deep sleep. Press **RESET** to turn it back on, and it resumes where you left off.
  - The battery still drains slowly while the device is off, so unplug the battery for long storage.

## What you need

- **[Freenove FNK0104N 3.5-inch ESP32-S3 Touch Display](https://store.freenove.com/products/fnk0104?variant=46006024995014)** (16 MB flash, 8 MB PSRAM). Freenove sells several sizes on that same page, so choose **"3.5 Inch IPS Touch FNK0104N"** and check that the model number on your board is FNK0104N. See [HARDWARE.md](HARDWARE.md) for details and [Freenove's hardware documentation](https://github.com/Freenove/Freenove_ESP32_S3_Display).
- **A microSD card**, preferably 8–32 GB, formatted as **FAT32** (not exFAT), plus a card reader if your computer doesn't have one.
- **A USB-C data cable.** A charge-only cable won't work.
- **A computer with Google Chrome or Microsoft Edge**, used with the free [Espressif web flasher](https://espressif.github.io/esptool-js/).

## Install in about 5 minutes

> **⚠️ This firmware works ONLY on the Freenove FNK0104N 3.5-inch ESP32-S3 board. It will not work on other boards or displays, including the Freenove 4-inch FNK0104S.**

1. **Download the files.** Go to the [KJV Pocket Bible releases page](https://github.com/TheSurvivalSummit/kjv-pocket-bible/releases) and download **KJV-Bible-1.1.10-FLASH-THIS.bin** and **KJV-SD-Card-kjv-folder.zip**.
2. **Prepare the memory card.** Format the microSD card as **FAT32** if it isn't already. Formatting erases the card, so save anything you want to keep first. Right-click the downloaded zip and choose **Extract All**, then copy the **kjv** folder to the top level of the memory card. The card should now contain `kjv/kjv.bin` and `kjv/kjv.idx`. Safely eject the card and put it in the board.
3. **Connect the board.** Plug the board into your computer with the USB-C data cable. In Chrome or Edge, open **[https://espressif.github.io/esptool-js/](https://espressif.github.io/esptool-js/)**, click **Connect**, choose the board's serial port, and click **Connect** again.
4. **Erase the board.** Click **Erase Flash** and wait for it to finish. This removes whatever is currently on the board; it does not erase your memory card.
5. **Flash the Bible.** Add **only** `KJV-Bible-1.1.10-FLASH-THIS.bin`, set its address to **`0x0`**, click **Program**, and wait until it finishes.
6. **Restart.** Press the **RESET** button on the board, or unplug it and plug it back in. The KJV Pocket Bible screen will appear.

**If the board doesn't show up when you click Connect:** hold the board's **BOOT** button, press and release **RESET**, then release **BOOT**, and try **Connect** again. If that doesn't help, try a different USB-C data cable.

See [FLASHING.md](FLASHING.md) and [START-HERE.txt](START-HERE.txt) for more help, and [UPDATING.md](UPDATING.md) to update a device without erasing it.

## Building from source

Install [Python 3](https://www.python.org/downloads/) and [PlatformIO](https://docs.platformio.org/en/latest/core/installation/index.html). PlatformIO downloads the ESP32 tools the first time you build.

```bash
python -m pip install platformio
pio run -e fnk0104n
python scripts/package_release.py
```

This creates two files in `release/`: `KJV-Bible-1.1.10-FLASH-THIS.bin`, which flashes over USB at `0x0`, and `kjv-update.bin`, for updating from the memory card.

To create the memory card data, run this with Python 3 (no extra packages needed):

```bash
python3 scripts/build_bible_data.py
```

The script downloads the King James Version in USFM format from [eBible.org](https://ebible.org/Scriptures/eng-kjv2006_usfm.zip), checks it against the expected checksum, and writes `sd/kjv/kjv.bin` and `sd/kjv/kjv.idx`. See [data_src/README.md](data_src/README.md). If you only need the finished files, download them from the releases page.

The fonts are already generated in `src/fonts/`. To regenerate them, install Pillow and run `scripts/build_fonts.py` with `KJV_FONT_DIR` pointing to a folder that contains the [Crimson Text](https://fonts.google.com/specimen/Crimson+Text) and [Inter](https://fonts.google.com/specimen/Inter) font folders, keeping these file names:

- `Crimson Text/CrimsonText-Regular.ttf`
- `Crimson Text/CrimsonText-Italic.ttf`
- `Crimson Text/CrimsonText-Bold.ttf`
- `Inter/Inter-VariableFont_opsz,wght.ttf`

### Tests and simulator

On Linux, install g++ and zlib, generate the Bible data as shown above, and run:

```bash
python3 scripts/run_host_tests.py                # run tests with AddressSanitizer and UndefinedBehaviorSanitizer
python3 scripts/run_host_tests.py --screenshots  # write simulator screenshots to screenshots/
```

| Folder | Contents |
|---|---|
| `src/` | Firmware, display and touch drivers, fonts, and reading interface |
| `scripts/` | Tools to build Bible data, fonts, and flashable firmware images |
| `tests/` | Automated tests |
| `sim/` | Desktop simulator screenshot generator |
| `LICENSES/` | Third-party license texts |

## Support and issues

If something doesn't work or you have a suggestion, please open an issue on the [Issues page](https://github.com/TheSurvivalSummit/kjv-pocket-bible/issues). Include your firmware version (Settings > About & Licenses), what you did, and what happened. The `last_reset.txt` file on the memory card can help with troubleshooting.

## Credits

Created and shared by **The Survival Summit** ([thesurvivalsummit.com](https://thesurvivalsummit.com)).

With thanks to [eBible.org](https://ebible.org) for the public-domain King James text, to Freenove for its board documentation, and to the makers of Arduino-ESP32, ESP-IDF, Crimson Text, and Inter. Full credits are in [NOTICE](NOTICE).

## License

Our code is released under the [MIT License](LICENSE). The King James Version text is in the public domain in the United States. Third-party components keep their own licenses; see [NOTICE](NOTICE).

This project is free forever. Share it freely with anyone who would enjoy it.
