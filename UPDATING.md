# Updating KJV Pocket Bible

> **⚠️ This firmware works ONLY on the Freenove FNK0104N 3.5-inch ESP32-S3 board. It will not work on other boards or displays, including the Freenove 4-inch FNK0104S.**

The Bible text does not change. Updates are only for firmware fixes.
Bookmarks, highlights, notes, and settings are stored on the microSD card.

SD-card updates work on devices already running version 1.1.0 or later. If your
device runs an older version, install the current firmware over USB once.

## 1. Update from the microSD card

1. Download **kjv-update.bin** from the [Releases page](https://github.com/TheSurvivalSummit/kjv-pocket-bible/releases), or get it from the **SD-UPDATE** folder of the FRESH release package.
   This is a different file from the USB file in **FLASH**. Do not use the SD
   update file in the USB web flasher, and do not copy the USB file to the card.
2. Copy **kjv-update.bin** to the top level (root) of the FAT32 microSD card.
   Do not put it inside the **kjv** folder.
3. Eject the card, insert it into the device, and turn the device on or press RESET.
4. The device checks the file. If it is valid, the screen shows
   **Updating... do not power off** with a progress bar.
5. After a successful update, the device renames the file to
   **kjv-update.done** and restarts. You can delete **kjv-update.done** later.
6. Check the version under Settings > About & Licenses.

If the file is damaged, incomplete, or made for another board, the device shows
a message, renames the rejected file to **kjv-update.rejected**, and starts the
firmware it already has.

Before flashing, the device checks the ESP32-S3 application image, its internal
checksums, the board tag (FNK0104N / ST77922), and the SHA-256 checksum.
The checksum detects accidental corruption; it is not a digital signature, so
install updates only from a trusted source.

The new firmware is written to the inactive OTA slot and read back for
verification. Only then is that slot selected for booting. If power is lost
before that step, the previous firmware remains selected. A completed update
is renamed before the switch so it does not install repeatedly. If power is
lost in the brief interval between renaming and switching, the old firmware
starts; rename **kjv-update.done** back to **kjv-update.bin** to try again.

**partitions.csv** defines two 4 MB application slots: app0 at 0x10000 and
app1 at 0x410000, within the 16 MB flash.

## 2. Update over USB

For a fresh installation, follow [FLASHING.md](FLASHING.md). Use the
**KJV-Bible-1.1.10-FLASH-THIS.bin** file (or the equivalent file for a newer
version) over USB.

## Building both files

    pio run -e fnk0104n
    python3 scripts/package_release.py

The packaging script creates the merged USB firmware and `kjv-update.bin` in
the `release/` folder.
