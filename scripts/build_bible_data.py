#!/usr/bin/env python3
"""
Clean-room KJV 1769 Oxford USFM -> Compact Binary + Inverted Index Builder.
Generates:
  - sd/kjv/kjv.bin  (compact binary Bible with italics and red-letter markup)
  - sd/kjv/kjv.idx  (precomputed inverted search index for instant <1s ESP32-S3 search)
  - tests/spot_check_verses.json (20 famous verses verbatim from source for automated testing)
License: MIT
"""

import glob
import hashlib
import json
import os
import re
import struct
import sys
import urllib.request
import zipfile
from collections import defaultdict

# Canonical 66 Protestant KJV books in exact order:
# (usfm_code, full_name, short_name, testament 0=OT/1=NT, section_id)
# Sections:
#   0=Law, 1=History (OT), 2=Poetry, 3=Major Prophets, 4=Minor Prophets,
#   5=Gospels, 6=History (NT), 7=Pauline Epistles, 8=General Epistles, 9=Prophecy
BOOKS = [
    ("GEN", "Genesis", "Gen", 0, 0),
    ("EXO", "Exodus", "Exod", 0, 0),
    ("LEV", "Leviticus", "Lev", 0, 0),
    ("NUM", "Numbers", "Num", 0, 0),
    ("DEU", "Deuteronomy", "Deut", 0, 0),
    ("JOS", "Joshua", "Josh", 0, 1),
    ("JDG", "Judges", "Judg", 0, 1),
    ("RUT", "Ruth", "Ruth", 0, 1),
    ("1SA", "1 Samuel", "1 Sam", 0, 1),
    ("2SA", "2 Samuel", "2 Sam", 0, 1),
    ("1KI", "1 Kings", "1 Kgs", 0, 1),
    ("2KI", "2 Kings", "2 Kgs", 0, 1),
    ("1CH", "1 Chronicles", "1 Chr", 0, 1),
    ("2CH", "2 Chronicles", "2 Chr", 0, 1),
    ("EZR", "Ezra", "Ezra", 0, 1),
    ("NEH", "Nehemiah", "Neh", 0, 1),
    ("EST", "Esther", "Esth", 0, 1),
    ("JOB", "Job", "Job", 0, 2),
    ("PSA", "Psalms", "Ps", 0, 2),
    ("PRO", "Proverbs", "Prov", 0, 2),
    ("ECC", "Ecclesiastes", "Eccl", 0, 2),
    ("SNG", "Song of Solomon", "Song", 0, 2),
    ("ISA", "Isaiah", "Isa", 0, 3),
    ("JER", "Jeremiah", "Jer", 0, 3),
    ("LAM", "Lamentations", "Lam", 0, 3),
    ("EZK", "Ezekiel", "Ezek", 0, 3),
    ("DAN", "Daniel", "Dan", 0, 3),
    ("HOS", "Hosea", "Hos", 0, 4),
    ("JOL", "Joel", "Joel", 0, 4),
    ("AMO", "Amos", "Amos", 0, 4),
    ("OBA", "Obadiah", "Obad", 0, 4),
    ("JON", "Jonah", "Jonah", 0, 4),
    ("MIC", "Micah", "Mic", 0, 4),
    ("NAM", "Nahum", "Nah", 0, 4),
    ("HAB", "Habakkuk", "Hab", 0, 4),
    ("ZEP", "Zephaniah", "Zeph", 0, 4),
    ("HAG", "Haggai", "Hag", 0, 4),
    ("ZEC", "Zechariah", "Zech", 0, 4),
    ("MAL", "Malachi", "Mal", 0, 4),
    ("MAT", "Matthew", "Matt", 1, 5),
    ("MRK", "Mark", "Mark", 1, 5),
    ("LUK", "Luke", "Luke", 1, 5),
    ("JHN", "John", "John", 1, 5),
    ("ACT", "Acts", "Acts", 1, 6),
    ("ROM", "Romans", "Rom", 1, 7),
    ("1CO", "1 Corinthians", "1 Cor", 1, 7),
    ("2CO", "2 Corinthians", "2 Cor", 1, 7),
    ("GAL", "Galatians", "Gal", 1, 7),
    ("EPH", "Ephesians", "Eph", 1, 7),
    ("PHP", "Philippians", "Phil", 1, 7),
    ("COL", "Colossians", "Col", 1, 7),
    ("1TH", "1 Thessalonians", "1 Thes", 1, 7),
    ("2TH", "2 Thessalonians", "2 Thes", 1, 7),
    ("1TI", "1 Timothy", "1 Tim", 1, 7),
    ("2TI", "2 Timothy", "2 Tim", 1, 7),
    ("TIT", "Titus", "Titus", 1, 7),
    ("PHM", "Philemon", "Phlm", 1, 7),
    ("HEB", "Hebrews", "Heb", 1, 8),
    ("JAS", "James", "Jas", 1, 8),
    ("1PE", "1 Peter", "1 Pet", 1, 8),
    ("2PE", "2 Peter", "2 Pet", 1, 8),
    ("1JN", "1 John", "1 John", 1, 8),
    ("2JN", "2 John", "2 John", 1, 8),
    ("3JN", "3 John", "3 John", 1, 8),
    ("JUD", "Jude", "Jude", 1, 8),
    ("REV", "Revelation", "Rev", 1, 9),
]

# Inline control bytes in kjv.bin verse text (UTF-8 / ASCII printable >= 0x20):
#   0x01 = start italic (\add)
#   0x02 = end italic (\add*)
#   0x03 = start red-letter (\wj)
#   0x04 = end red-letter (\wj*)
ITAL_ON  = "\x01"
ITAL_OFF = "\x02"
RED_ON   = "\x03"
RED_OFF  = "\x04"

def clean_usfm_verse(raw: str) -> str:
    """Convert USFM inline markup to clean text with control codes for italics and red letter."""
    s = raw
    # Remove footnotes \f ... \f* and cross-refs \x ... \x*
    s = re.sub(r'\\f\b.*?\\f\*', '', s)
    s = re.sub(r'\\x\b.*?\\x\*', '', s)
    # Remove Strong's word tags: \w text|strong="..."\w* or \+w text|strong="..."\+w*
    s = re.sub(r'\\\+?w\s+([^|\\]+?)(?:\|[^\\]*?)?\\\+?w\*', r'\1', s)
    # Convert \wj / \+wj (words of Jesus) to RED_ON / RED_OFF
    s = re.sub(r'\\\+?wj\s+', RED_ON, s)
    s = re.sub(r'\\\+?wj\*', RED_OFF, s)
    # Convert \add / \+add (supplied words in italics) to ITAL_ON / ITAL_OFF
    s = re.sub(r'\\\+?add\s+', ITAL_ON, s)
    s = re.sub(r'\\\+?add\*', ITAL_OFF, s)
    # Remove \nd (LORD small caps wrapper, keep text) and \+nd
    s = re.sub(r'\\\+?nd\s+', '', s)
    s = re.sub(r'\\\+?nd\*', '', s)
    # Remove any other USFM inline markers like \bk, \qs, \tl, \sc
    s = re.sub(r'\\\+?[a-z]+[0-9]*\*', '', s)
    s = re.sub(r'\\\+?[a-z]+[0-9]*\s+', '', s)
    # Remove pilcrow ¶ (optional paragraph mark in KJV) or keep clean space
    s = s.replace('¶', '')
    # Normalize curly quotes / dashes to clean ASCII so fonts render 100% crisply
    s = s.replace('\u2018', "'").replace('\u2019', "'")
    s = s.replace('\u201c', '"').replace('\u201d', '"')
    s = s.replace('\u2014', ' - ').replace('\u2013', '-')
    # Collapse whitespace
    s = re.sub(r'[ \t]+', ' ', s).strip()
    # Clean spaces immediately after RED_ON/ITAL_ON or before RED_OFF/ITAL_OFF
    s = re.sub(r'\x03 +', RED_ON, s)
    s = re.sub(r' +\x04', RED_OFF, s)
    s = re.sub(r'\x01 +', ITAL_ON, s)
    s = re.sub(r' +\x02', ITAL_OFF, s)
    return s

def strip_controls(s: str) -> str:
    return re.sub(r'[\x01-\x04]', '', s)

def tokenize(s: str):
    plain = strip_controls(s).lower()
    return re.findall(r"[a-z]+(?:'[a-z]+)?", plain)

def parse_usfm_book(filepath: str):
    chapters = {}
    cur_ch = 0
    cur_v = 0
    buf = []

    def flush():
        nonlocal cur_ch, cur_v, buf
        if cur_ch > 0 and cur_v > 0:
            text = clean_usfm_verse(' '.join(buf))
            if cur_ch not in chapters:
                chapters[cur_ch] = {}
            chapters[cur_ch][cur_v] = text
        buf = []

    with open(filepath, 'r', encoding='utf-8-sig') as f:
        for line in f:
            line = line.rstrip('\r\n')
            if not line.strip():
                continue
            m_c = re.match(r'^\\c\s+(\d+)', line)
            if m_c:
                flush()
                cur_ch = int(m_c.group(1))
                cur_v = 0
                continue
            m_v = re.match(r'^\\v\s+(\d+)\s*(.*)', line)
            if m_v:
                flush()
                cur_v = int(m_v.group(1))
                buf = [m_v.group(2)]
                continue
            # Skip book headers, psalm superscriptions (\d) and paragraph markers when before verse 1
            if cur_v > 0:
                # Paragraph/poetry continuation lines inside a verse
                if re.match(r'^\\(p|q\d*|m|pi\d*|b|nb|li\d*)\b', line):
                    rest = re.sub(r'^\\[a-z]+[0-9]*\s*', '', line)
                    if rest:
                        buf.append(rest)
                elif not line.startswith('\\'):
                    buf.append(line)
                elif re.match(r'^\\(wj|add|w|nd|\+)', line):
                    buf.append(line)
                # Note: skip \s, \d, \r, \id, \h, \toc, \mt
    flush()
    return chapters

def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    zip_path = os.path.join(root, "data_src", "eng-kjv2006_usfm.zip")
    usfm_dir = os.path.join(root, "data_src", "usfm")
    out_dir = os.path.join(root, "sd", "kjv")
    url = "https://ebible.org/Scriptures/eng-kjv2006_usfm.zip"
    expected_sha256 = "66d1480f2ce891547d0006cde812eafca759876d74d928b161770475a1e2e56e"

    os.makedirs(os.path.dirname(zip_path), exist_ok=True)
    if not os.path.exists(zip_path):
        print(f"Downloading {url}")
        req = urllib.request.Request(url, headers={"User-Agent": "KJV-Pocket-Bible"})
        try:
            with urllib.request.urlopen(req, timeout=60) as response:
                downloaded = response.read()
        except OSError as e:
            raise SystemExit(
                f"Download failed: {e}\n"
                f"Download the archive from {url} and save it as data_src/eng-kjv2006_usfm.zip."
            )
    else:
        with open(zip_path, 'rb') as f:
            downloaded = f.read()

    src_sha256 = hashlib.sha256(downloaded).hexdigest()
    if src_sha256 != expected_sha256:
        raise SystemExit(
            f"Unexpected source archive checksum: {src_sha256}\n"
            f"Expected: {expected_sha256}. The eBible.org archive may have changed; "
            "see data_src/README.md. No Bible data was written."
        )
    if not os.path.exists(zip_path):
        with open(zip_path, 'wb') as f:
            f.write(downloaded)

    # Always rebuild from the verified archive.
    os.makedirs(usfm_dir, exist_ok=True)
    os.makedirs(out_dir, exist_ok=True)
    with zipfile.ZipFile(zip_path, 'r') as zf:
        for name in zf.namelist():
            if name.endswith(".usfm") and os.path.basename(name) == name:
                with open(os.path.join(usfm_dir, name), "wb") as f:
                    f.write(zf.read(name))

    # Map USFM code -> file path
    code_to_file = {}
    for fp in glob.glob(os.path.join(usfm_dir, "*.usfm")):
        with open(fp, 'r', encoding='utf-8-sig') as f:
            first = f.readline()
            m = re.match(r'^\\id\s+([A-Z0-9]{3})', first)
            if m:
                code_to_file[m.group(1)] = fp

    # Parse all 66 books
    all_books_data = []
    total_chapters = 0
    total_verses = 0
    red_verses = 0
    ital_verses = 0

    # Global verse list: (book_idx, ch_num, v_num, encoded_text)
    global_verses = []

    for b_idx, (code, name, short, testament, section) in enumerate(BOOKS):
        assert code in code_to_file, f"Missing USFM file for {code}"
        ch_map = parse_usfm_book(code_to_file[code])
        ch_nums = sorted(ch_map.keys())
        assert ch_nums == list(range(1, len(ch_nums) + 1)), f"Chapter gap in {name}"
        ch_list = []
        for ch in ch_nums:
            v_map = ch_map[ch]
            v_nums = sorted(v_map.keys())
            assert v_nums == list(range(1, len(v_nums) + 1)), f"Verse gap in {name} {ch}: {v_nums[:5]}..{v_nums[-5:]}"
            v_list = []
            for v in v_nums:
                txt = v_map[v]
                if RED_ON in txt:
                    red_verses += 1
                if ITAL_ON in txt:
                    ital_verses += 1
                v_list.append(txt)
                global_verses.append((b_idx, ch, v, txt))
            ch_list.append(v_list)
            total_verses += len(v_list)
        total_chapters += len(ch_list)
        all_books_data.append(ch_list)

    print(f"Parsed {len(all_books_data)} books, {total_chapters} chapters, {total_verses} verses.")
    print(f"Verses with red-letter markup: {red_verses}, with italics markup: {ital_verses}")
    assert len(all_books_data) == 66, f"Expected 66 books, got {len(all_books_data)}"
    assert total_chapters == 1189, f"Expected 1189 chapters, got {total_chapters}"
    assert total_verses == 31102, f"Expected 31102 verses, got {total_verses}"

    # -----------------------------------------------------------------------
    # Write sd/kjv/kjv.bin
    # Format (little-endian):
    #   Header (32 bytes):
    #     magic: 4s = b"KJV1"
    #     version: uint16 = 1
    #     book_count: uint16 = 66
    #     chapter_count: uint16 = 1189
    #     reserved: uint16 = 0
    #     verse_count: uint32 = 31102
    #     books_offset: uint32
    #     chapters_offset: uint32
    #     verses_offset: uint32
    #     text_offset: uint32
    #   BookEntry[66] (36 bytes each):
    #     name: 20s (null-terminated)
    #     short_name: 8s (null-terminated)
    #     testament: uint8
    #     section: uint8
    #     chapter_count: uint16
    #     first_chapter_idx: uint16
    #     pad: uint16
    #   ChapterEntry[1189] (8 bytes each):
    #     book_idx: uint8
    #     chapter_num: uint8 (1..150)
    #     verse_count: uint16
    #     first_verse_id: uint32 (0..31101)
    #   VerseEntry[31102] (8 bytes each):
    #     text_offset: uint32 (relative to text_offset)
    #     text_len: uint16
    #     book_idx: uint8
    #     chapter_num: uint8
    #     -- Wait: let's include verse_num too! 10 bytes or pack:
    #     Actually 8 bytes is super clean:
    #       text_offset: uint32 (relative to text_offset)
    #       text_len: uint16
    #       book_idx: uint8
    #       chapter_num: uint8 (verse_num can be stored as uint8 too -> 12 bytes or pack chapter+verse!)
    #     Let's use 12 bytes (or 8 bytes + 1 byte verse_num padded to 12? No, 10 bytes? Let's use 12 bytes aligned):
    #       text_offset: uint32
    #       text_len: uint16
    #       book_idx: uint8
    #       chapter_num: uint8
    #       verse_num: uint8
    #       flags: uint8 (bit0=has_red, bit1=has_ital)
    #       pad: uint16
    # -----------------------------------------------------------------------
    book_entries = bytearray()
    chapter_entries = bytearray()
    verse_entries = bytearray()
    text_blob = bytearray()

    ch_global_idx = 0
    v_global_id = 0
    for b_idx, ch_list in enumerate(all_books_data):
        code, name, short, testament, section = BOOKS[b_idx]
        name_b = name.encode('ascii')[:19].ljust(20, b'\x00')
        short_b = short.encode('ascii')[:7].ljust(8, b'\x00')
        book_entries += struct.pack('<20s8sBBHHH', name_b, short_b, testament, section, len(ch_list), ch_global_idx, 0)
        for ch_i, v_list in enumerate(ch_list):
            ch_num = ch_i + 1
            chapter_entries += struct.pack('<BBHI', b_idx, ch_num, len(v_list), v_global_id)
            for v_i, txt in enumerate(v_list):
                v_num = v_i + 1
                enc = txt.encode('utf-8')
                off = len(text_blob)
                flags = (1 if RED_ON in txt else 0) | (2 if ITAL_ON in txt else 0)
                verse_entries += struct.pack('<IHBBBBH', off, len(enc), b_idx, ch_num, v_num, flags, 0)
                text_blob += enc
                v_global_id += 1
            ch_global_idx += 1

    header_size = 32
    books_offset = header_size
    chapters_offset = books_offset + len(book_entries)
    verses_offset = chapters_offset + len(chapter_entries)
    text_offset = verses_offset + len(verse_entries)

    header = struct.pack(
        '<4sHHHHI4I',
        b'KJV1', 1, len(all_books_data), total_chapters, 0, total_verses,
        books_offset, chapters_offset, verses_offset, text_offset
    )
    kjv_bin_path = os.path.join(out_dir, "kjv.bin")
    with open(kjv_bin_path, 'wb') as f:
        f.write(header)
        f.write(book_entries)
        f.write(chapter_entries)
        f.write(verse_entries)
        f.write(text_blob)

    print(f"Wrote {kjv_bin_path}: {os.path.getsize(kjv_bin_path):,} bytes")

    # -----------------------------------------------------------------------
    # Write sd/kjv/kjv.idx (Compact Inverted Search Index)
    # Every unique lowercase word -> sorted array of uint16 verse_ids (0..31101 fits in uint16!).
    # Format (little-endian):
    #   Header (24 bytes):
    #     magic: 4s = b"KJI1"
    #     version: uint16 = 1
    #     word_count: uint16
    #     dict_offset: uint32 (sorted array of DictEntry[word_count], 24 bytes each for binary search!)
    #     postings_offset: uint32
    #     total_postings: uint32
    #     reserved: uint32
    #   DictEntry[word_count] (24 bytes each, fixed-width for O(log N) binary search with <=14 seeks or 1 RAM load!):
    #     word: 16s (null-padded ASCII lowercase)
    #     postings_offset: uint32 (byte offset relative to postings_offset)
    #     df: uint16 (number of distinct verses containing this word)
    #     reserved: uint16
    #   Postings: delta-varint or raw uint16?
    #     Raw uint16 sorted verse IDs: total postings ~ 680K * 2 bytes = ~1.36 MB!
    #     Wait: raw uint16 means ZERO decompression overhead AND direct two-pointer intersection on ESP32-S3!
    #     Let's check size: 1.36 MB on a multi-GB SD card, and reading a word's posting list is ONE single SD read!
    #     And DictEntry[12,500] * 24 bytes = ~300 KB (fits comfortably in ESP32-S3's 8MB PSRAM on boot -> ZERO SD seeks for dictionary lookup!).
    # -----------------------------------------------------------------------
    postings = defaultdict(list)
    for vid, (b_idx, ch, v, txt) in enumerate(global_verses):
        seen = set()
        for tok in tokenize(txt):
            if len(tok) > 15:
                tok = tok[:15]
            if tok not in seen:
                seen.add(tok)
                postings[tok].append(vid)

    words_sorted = sorted(postings.keys())
    dict_bytes = bytearray()
    post_bytes = bytearray()
    total_postings = 0

    for w in words_sorted:
        vids = postings[w]
        w_b = w.encode('ascii')[:15].ljust(16, b'\x00')
        p_off = len(post_bytes)
        dict_bytes += struct.pack('<16sIHH', w_b, p_off, len(vids), 0)
        for vid in vids:
            post_bytes += struct.pack('<H', vid)
        total_postings += len(vids)

    idx_header_size = 24
    dict_offset = idx_header_size
    postings_offset = dict_offset + len(dict_bytes)
    idx_header = struct.pack(
        '<4sHHIIII',
        b'KJI1', 1, len(words_sorted), dict_offset, postings_offset, total_postings, 0
    )
    kjv_idx_path = os.path.join(out_dir, "kjv.idx")
    with open(kjv_idx_path, 'wb') as f:
        f.write(idx_header)
        f.write(dict_bytes)
        f.write(post_bytes)

    print(f"Wrote {kjv_idx_path}: {os.path.getsize(kjv_idx_path):,} bytes ({len(words_sorted):,} unique words, {total_postings:,} postings)")

    # Export 20 famous verses verbatim for automated test verification
    famous_refs = [
        (0, 1, 1),    # Genesis 1:1
        (1, 20, 3),   # Exodus 20:3
        (18, 23, 1),  # Psalm 23:1
        (18, 23, 4),  # Psalm 23:4
        (18, 119, 105), # Psalm 119:105
        (19, 3, 5),   # Proverbs 3:5
        (22, 40, 31), # Isaiah 40:31
        (22, 53, 5),  # Isaiah 53:5
        (23, 29, 11), # Jeremiah 29:11
        (39, 5, 3),   # Matthew 5:3
        (39, 6, 9),   # Matthew 6:9
        (39, 28, 19), # Matthew 28:19
        (42, 1, 1),   # John 1:1
        (42, 3, 16),  # John 3:16
        (42, 11, 35), # John 11:35
        (42, 14, 6),  # John 14:6
        (44, 8, 28),  # Romans 8:28
        (45, 13, 13), # 1 Corinthians 13:13
        (49, 4, 13),  # Philippians 4:13
        (65, 21, 4),  # Revelation 21:4
    ]
    spot_checks = []
    for b_idx, ch, v in famous_refs:
        raw_enc = all_books_data[b_idx][ch - 1][v - 1]
        spot_checks.append({
            "book_idx": b_idx,
            "book_name": BOOKS[b_idx][1],
            "chapter": ch,
            "verse": v,
            "plain": strip_controls(raw_enc),
            "has_red": RED_ON in raw_enc,
            "has_ital": ITAL_ON in raw_enc,
        })
    spot_path = os.path.join(root, "tests", "spot_check_verses.json")
    with open(spot_path, 'w', encoding='utf-8') as f:
        json.dump({"source_sha256": src_sha256, "verses": spot_checks}, f, indent=2)
    print(f"Wrote {spot_path} (20 famous verses)")

    # Print sample John 3:16 and Psalm 23:1
    print("Sample Psalm 23:1:", repr(all_books_data[18][22][0]))
    print("Sample John 3:16:", repr(all_books_data[42][2][15]))
    print("Sample 1 Cor 13:13:", repr(all_books_data[45][12][12]))

if __name__ == "__main__":
    main()
