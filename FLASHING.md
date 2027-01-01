# Installing KJV Pocket Bible

> **⚠️ This firmware works ONLY on the Freenove FNK0104N 3.5-inch ESP32-S3 board. It will not work on other boards or displays, including the Freenove 4-inch FNK0104S.**

Official board: [Freenove FNK0104N](https://store.freenove.com/products/fnk0104?variant=46006024995014).

## 1. Prepare the microSD card

1. Put the microSD card in your computer. In Windows File Explorer, right-click the card and check that it is **FAT32**. To format it, right-click the card, choose **Format...**, select **FAT32**, and click **Start**. **Formatting erases everything on the card.**
2. An 8–32 GB card is easiest. Windows usually can't format a 64 GB or larger card as FAT32, and exFAT cards will not work in this device.
3. Download [KJV-SD-Card-kjv-folder.zip](https://github.com/TheSurvivalSummit/kjv-pocket-bible/releases) from the Releases page, right-click it, and choose **Extract All**.
4. Copy the **kjv** folder itself to the top level (root) of the microSD card:
   ```text
   (top level of the SD card)
   └── kjv/
       ├── kjv.bin
       └── kjv.idx
   ```
5. Safely eject the card and insert it into the board.

The device creates its own file in the `kjv` folder to save bookmarks, highlights, notes, and settings.

## 2. Flash over USB

Only one firmware file is needed. Both the main firmware and the optional diagnostic are complete images; never flash them together.

1. Download **KJV-Bible-1.1.10-FLASH-THIS.bin** from the [Releases page](https://github.com/TheSurvivalSummit/kjv-pocket-bible/releases).
   - **MD5**: `9b0549037825b28a7addddf5d1098a2c`
   - To check it on Windows, open PowerShell in the folder where you saved the file and run `Get-FileHash .\KJV-Bible-1.1.10-FLASH-THIS.bin -Algorithm MD5`.
2. Connect the FNK0104N to your computer with a **USB-C data cable**, not a charge-only cable.
3. In **Google Chrome** or **Microsoft Edge**, open **[Espressif esptool-js](https://espressif.github.io/esptool-js/)**.
4. Click **Connect**, select the **USB JTAG / Serial Debug Unit (COMx)** port, and click **Connect**. If it doesn't appear, hold **BOOT**, press and release **RESET**, release **BOOT**, and try again.
5. Click **Erase Flash** and wait for it to finish. This erases the board's internal memory, not the memory card.
6. Under **Program**, choose **KJV-Bible-1.1.10-FLASH-THIS.bin** and set the address to **`0x0`**.
7. Click **Program** and wait until it finishes. Don't unplug the board while it's programming.
8. Press **RESET** on the board, or unplug and reconnect the USB cable.

## Troubleshooting

- **The device can't read the memory card:** check that the card is FAT32 and that the `kjv` folder is at the top level, not nested inside another folder.
- **If the screen goes blank:** reopen the Espressif web flasher and connect to the board. Open the **Console** tab, set the baud rate to **115200**, and press **RESET**. Lines starting with `[KJV]` show the reset reason, memory, memory card status, touches, and screen changes. You can share those lines, or the `last_reset.txt` file from the memory card, in an [issue](https://github.com/TheSurvivalSummit/kjv-pocket-bible/issues).
