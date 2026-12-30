#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "../platform/hal.h"

static constexpr uint8_t CTRL_ITAL_ON  = 0x01;
static constexpr uint8_t CTRL_ITAL_OFF = 0x02;
static constexpr uint8_t CTRL_RED_ON   = 0x03;
static constexpr uint8_t CTRL_RED_OFF  = 0x04;

struct BookInfo {
    char name[20];
    char short_name[8];
    uint8_t testament;     // 0 = OT, 1 = NT
    uint8_t section;       // 0..9
    uint16_t chapter_count;
    uint16_t first_chapter_idx;
};

struct ChapterInfo {
    uint8_t book_idx;
    uint8_t chapter_num;   // 1-based
    uint16_t verse_count;
    uint32_t first_verse_id; // 0..31101
};

struct VerseMeta {
    uint32_t text_offset;
    uint16_t text_len;
    uint8_t book_idx;
    uint8_t chapter_num;
    uint8_t verse_num;
    uint8_t flags;         // bit0=red, bit1=ital
};

struct Verse {
    uint32_t id;
    uint8_t book_idx;
    uint8_t chapter;
    uint8_t verse;
    std::string text;      // contains CTRL_* inline markup bytes
};

struct BibleRef {
    uint8_t book = 0;      // 0..65
    uint8_t chapter = 1;   // 1..N
    uint8_t verse = 1;     // 1..N
    constexpr BibleRef() = default;
    constexpr BibleRef(uint8_t b, uint8_t c, uint8_t v) : book(b), chapter(c), verse(v) {}
    bool operator==(const BibleRef& o) const {
        return book == o.book && chapter == o.chapter && verse == o.verse;
    }
};

class BibleData {
public:
    bool load(HAL& hal, const char* path = "/kjv/kjv.bin");
    bool isLoaded() const { return loaded_; }
    void unload() { loaded_ = false; }

    uint16_t bookCount() const { return static_cast<uint16_t>(books_.size()); }
    uint16_t chapterCount() const { return static_cast<uint16_t>(chapters_.size()); }
    uint32_t verseCount() const { return verse_count_; }

    const BookInfo& book(uint8_t idx) const { return books_[idx]; }
    const ChapterInfo& chapterInfo(uint8_t book_idx, uint8_t ch_num) const;
    const ChapterInfo& chapterByGlobalIdx(uint16_t gidx) const { return chapters_[gidx < chapters_.size() ? gidx : 0]; }
    // Null instead of an out-of-range reference.
    const ChapterInfo* chapterByGlobalIdxSafe(uint16_t gidx) const { return gidx < chapters_.size() ? &chapters_[gidx] : nullptr; }
    // Clamp a saved or computed reference to a real book/chapter/verse.
    BibleRef clampRef(BibleRef ref) const;
    uint16_t globalChapterIdx(uint8_t book_idx, uint8_t ch_num) const;

    bool loadChapter(HAL& hal, uint8_t book_idx, uint8_t ch_num, std::vector<Verse>& out);
    bool loadVerseById(HAL& hal, uint32_t vid, Verse& out);
    bool loadVerseMeta(HAL& hal, uint32_t vid, VerseMeta& out);
    uint32_t refToVerseId(const BibleRef& ref) const;

    static std::string stripMarkup(const std::string& s);
    static const char* sectionName(uint8_t section);

    // Format "John 3:16" or "Psalm 23:1"
    std::string formatRef(const BibleRef& ref, bool include_verse = true) const;
    std::string formatShortRef(const BibleRef& ref) const;

private:
    bool loaded_ = false;
    std::string path_;
    uint32_t verse_count_ = 0;
    uint32_t verses_offset_ = 0;
    uint32_t text_offset_ = 0;
    std::vector<BookInfo> books_;
    std::vector<ChapterInfo> chapters_;
    std::vector<VerseMeta> verse_meta_; // 31,102 * 12B = ~373 KB (fits cleanly in PSRAM)
};
