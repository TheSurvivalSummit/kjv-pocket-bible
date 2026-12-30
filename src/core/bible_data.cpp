#include "bible_data.h"
#include <cstring>
#include <cstdio>

static uint16_t rd16(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool BibleData::load(HAL& hal, const char* path) {
    loaded_ = false;
    path_ = path;
    books_.clear();
    chapters_.clear();
    verse_meta_.clear();

    if (!hal.sdReady()) return false;
    if (!hal.fileExists(path) && std::strcmp(path, "/kjv/kjv.bin") == 0 && hal.fileExists("/kjv.bin")) {
        path = "/kjv.bin";  // card has the Bible files at the root
        path_ = path;
    }
    if (!hal.fileExists(path)) return false;

    uint8_t hdr[32];
    if (!hal.readFileRange(path, 0, hdr, 32)) return false;
    if (std::memcmp(hdr, "KJV1", 4) != 0) return false;

    uint16_t ver = rd16(hdr + 4);
    uint16_t bcnt = rd16(hdr + 6);
    uint16_t ccnt = rd16(hdr + 8);
    uint32_t vcnt = rd32(hdr + 12);
    uint32_t b_off = rd32(hdr + 16);
    uint32_t c_off = rd32(hdr + 20);
    uint32_t v_off = rd32(hdr + 24);
    uint32_t t_off = rd32(hdr + 28);

    if (ver != 1 || bcnt != 66 || ccnt == 0 || vcnt == 0) return false;

    std::vector<uint8_t> bbuf(bcnt * 36);
    if (!hal.readFileRange(path, b_off, bbuf.data(), bbuf.size())) return false;
    books_.resize(bcnt);
    for (uint16_t i = 0; i < bcnt; ++i) {
        const uint8_t* p = bbuf.data() + i * 36;
        std::memcpy(books_[i].name, p, 20);
        books_[i].name[19] = '\0';
        std::memcpy(books_[i].short_name, p + 20, 8);
        books_[i].short_name[7] = '\0';
        books_[i].testament = p[28];
        books_[i].section = p[29];
        books_[i].chapter_count = rd16(p + 30);
        books_[i].first_chapter_idx = rd16(p + 32);
    }

    std::vector<uint8_t> cbuf(ccnt * 8);
    if (!hal.readFileRange(path, c_off, cbuf.data(), cbuf.size())) return false;
    chapters_.resize(ccnt);
    for (uint16_t i = 0; i < ccnt; ++i) {
        const uint8_t* p = cbuf.data() + i * 8;
        chapters_[i].book_idx = p[0];
        chapters_[i].chapter_num = p[1];
        chapters_[i].verse_count = rd16(p + 2);
        chapters_[i].first_verse_id = rd32(p + 4);
    }

    // Load verse metadata table into RAM/PSRAM (373 KB) for instant O(1) lookups
    std::vector<uint8_t> vbuf(vcnt * 12);
    if (!hal.readFileRange(path, v_off, vbuf.data(), vbuf.size())) return false;
    verse_meta_.resize(vcnt);
    for (uint32_t i = 0; i < vcnt; ++i) {
        if ((i & 2047u) == 0) hal.serviceWatchdog();
        const uint8_t* p = vbuf.data() + i * 12;
        verse_meta_[i].text_offset = rd32(p);
        verse_meta_[i].text_len = rd16(p + 4);
        verse_meta_[i].book_idx = p[6];
        verse_meta_[i].chapter_num = p[7];
        verse_meta_[i].verse_num = p[8];
        verse_meta_[i].flags = p[9];
    }

    // Reject inconsistent tables so later lookups can never run off the end.
    for (uint16_t i = 0; i < bcnt; ++i) {
        const BookInfo& b = books_[i];
        if (b.chapter_count == 0 || (uint32_t)b.first_chapter_idx + b.chapter_count > ccnt) {
            loaded_ = false; books_.clear(); chapters_.clear(); verse_meta_.clear();
            return false;
        }
    }
    for (uint16_t i = 0; i < ccnt; ++i) {
        const ChapterInfo& c = chapters_[i];
        if (c.book_idx >= bcnt || c.verse_count == 0 ||
            (uint64_t)c.first_verse_id + c.verse_count > vcnt) {
            loaded_ = false; books_.clear(); chapters_.clear(); verse_meta_.clear();
            return false;
        }
    }

    verse_count_ = vcnt;
    verses_offset_ = v_off;
    text_offset_ = t_off;
    loaded_ = true;
    return true;
}

uint16_t BibleData::globalChapterIdx(uint8_t book_idx, uint8_t ch_num) const {
    if (book_idx >= books_.size()) book_idx = 0;
    const auto& b = books_[book_idx];
    if (ch_num < 1) ch_num = 1;
    if (ch_num > b.chapter_count) ch_num = (uint8_t)b.chapter_count;
    return b.first_chapter_idx + (ch_num - 1);
}

const ChapterInfo& BibleData::chapterInfo(uint8_t book_idx, uint8_t ch_num) const {
    return chapters_[globalChapterIdx(book_idx, ch_num)];
}

uint32_t BibleData::refToVerseId(const BibleRef& ref) const {
    if (!loaded_) return 0;
    const auto& ci = chapterInfo(ref.book, ref.chapter);
    uint16_t v = ref.verse;
    if (v < 1) v = 1;
    if (v > ci.verse_count) v = ci.verse_count;
    return ci.first_verse_id + (v - 1);
}

bool BibleData::loadChapter(HAL& hal, uint8_t book_idx, uint8_t ch_num, std::vector<Verse>& out) {
    out.clear();
    if (!loaded_ || !hal.sdReady()) return false;
    const auto& ci = chapterInfo(book_idx, ch_num);
    if (ci.verse_count == 0) return false;

    uint32_t first_id = ci.first_verse_id;
    uint32_t last_id = first_id + ci.verse_count - 1;
    if (last_id >= verse_count_) return false;

    // Single contiguous SD read for the entire chapter!
    uint32_t start_off = verse_meta_[first_id].text_offset;
    uint32_t end_off = verse_meta_[last_id].text_offset + verse_meta_[last_id].text_len;
    if (end_off < start_off) return false;

    std::string blob(end_off - start_off, '\0');
    if (!hal.readFileRange(path_.c_str(), text_offset_ + start_off, &blob[0], blob.size())) {
        return false;
    }

    out.reserve(ci.verse_count);
    for (uint16_t i = 0; i < ci.verse_count; ++i) {
        const auto& vm = verse_meta_[first_id + i];
        Verse v;
        v.id = first_id + i;
        v.book_idx = vm.book_idx;
        v.chapter = vm.chapter_num;
        v.verse = vm.verse_num;
        v.text.assign(blob, vm.text_offset - start_off, vm.text_len);
        out.push_back(std::move(v));
    }
    return true;
}

bool BibleData::loadVerseMeta(HAL&, uint32_t vid, VerseMeta& out) {
    if (!loaded_ || vid >= verse_count_) return false;
    out = verse_meta_[vid];
    return true;
}

bool BibleData::loadVerseById(HAL& hal, uint32_t vid, Verse& out) {
    if (!loaded_ || vid >= verse_count_ || !hal.sdReady()) return false;
    const auto& vm = verse_meta_[vid];
    out.id = vid;
    out.book_idx = vm.book_idx;
    out.chapter = vm.chapter_num;
    out.verse = vm.verse_num;
    out.text.assign(vm.text_len, '\0');
    if (vm.text_len > 0) {
        if (!hal.readFileRange(path_.c_str(), text_offset_ + vm.text_offset, &out.text[0], vm.text_len)) {
            return false;
        }
    }
    return true;
}

std::string BibleData::stripMarkup(const std::string& s) {
    std::string r;
    r.reserve(s.size());
    for (unsigned char c : s) {
        if (c >= 0x20) r.push_back((char)c);
    }
    return r;
}

const char* BibleData::sectionName(uint8_t section) {
    static const char* NAMES[10] = {
        "Law", "History", "Poetry", "Major Prophets", "Minor Prophets",
        "Gospels", "History", "Pauline Epistles", "General Epistles", "Prophecy"
    };
    return section < 10 ? NAMES[section] : "";
}

std::string BibleData::formatRef(const BibleRef& ref, bool include_verse) const {
    if (!loaded_ || ref.book >= books_.size()) return "";
    const char* bname = books_[ref.book].name;
    // Singular "Psalm 23:1" is traditional & natural
    if (ref.book == 18) bname = "Psalm";
    char buf[48];
    if (include_verse) {
        std::snprintf(buf, sizeof(buf), "%s %u:%u", bname, (unsigned)ref.chapter, (unsigned)ref.verse);
    } else {
        std::snprintf(buf, sizeof(buf), "%s %u", bname, (unsigned)ref.chapter);
    }
    return buf;
}

std::string BibleData::formatShortRef(const BibleRef& ref) const {
    if (!loaded_ || ref.book >= books_.size()) return "";
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%s %u:%u", books_[ref.book].short_name, (unsigned)ref.chapter, (unsigned)ref.verse);
    return buf;
}

BibleRef BibleData::clampRef(BibleRef ref) const {
    if (!loaded_ || books_.empty()) return BibleRef{0, 1, 1};
    if (ref.book >= books_.size()) ref.book = 0;
    const BookInfo& b = books_[ref.book];
    if (ref.chapter < 1) ref.chapter = 1;
    if (ref.chapter > b.chapter_count) ref.chapter = (uint8_t)b.chapter_count;
    const ChapterInfo& ci = chapterInfo(ref.book, ref.chapter);
    if (ref.verse < 1) ref.verse = 1;
    if (ref.verse > ci.verse_count) ref.verse = (uint8_t)(ci.verse_count > 255 ? 255 : ci.verse_count);
    return ref;
}
