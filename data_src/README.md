# Bible text source

KJV Pocket Bible uses the **King James Version, 1769 Oxford Standard Text**, distributed by **eBible.org**:

- Download: https://ebible.org/Scriptures/eng-kjv2006_usfm.zip
- About this edition: https://ebible.org/kjv/
- SHA-256 of the archive used for version 1.1.9: `66d1480f2ce891547d0006cde812eafca759876d74d928b161770475a1e2e56e`

The King James Version is in the **public domain in the United States**. eBible.org states that you may copy the King James Version freely. In the United Kingdom, printing and publishing the Authorized (King James) Version is subject to the Crown's rights under Royal Letters Patent.

The device includes the 66 books of the Old and New Testaments only.

## Rebuilding the memory card files

From the project folder, run:

```bash
python3 scripts/build_bible_data.py
```

The script downloads the archive if it is missing and writes `sd/kjv/kjv.bin` (the Bible text) and `sd/kjv/kjv.idx` (the search index). It also regenerates `tests/spot_check_verses.json`.

To work offline, download the archive yourself and save it as `data_src/eng-kjv2006_usfm.zip`.

If the script reports a checksum mismatch, eBible.org may have updated its archive. You can use the ready-made memory card files from the [releases page](https://github.com/TheSurvivalSummit/kjv-pocket-bible/releases), or inspect the new archive before updating the checksum in the script.
