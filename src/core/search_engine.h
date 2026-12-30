#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "bible_data.h"
#include "../platform/hal.h"

enum class SearchFilter : uint8_t {
    All = 0,
    OldTestament = 1,
    NewTestament = 2,
    CurrentBook = 3
};

struct SearchHit {
    uint32_t verse_id;
    uint8_t book_idx;
    uint8_t chapter;
    uint8_t verse;
    std::string snippet; // plain text
};

struct SearchResult {
    std::vector<SearchHit> hits;       // capped to max_hits for UI display
    uint32_t total_matches = 0;        // exact total matching verses
    uint16_t book_counts[66] = {0};    // exact matches per book
    uint32_t elapsed_us = 0;           // measured execution time in microseconds
    uint32_t sd_reads = 0;             // number of SD reads performed (for ESP32 estimate)
    uint32_t sd_bytes = 0;             // bytes read from SD
};

class SearchEngine {
public:
    bool load(HAL& hal, const char* path = "/kjv/kjv.idx");
    bool isLoaded() const { return loaded_; }
    uint16_t wordCount() const { return static_cast<uint16_t>(dict_.size()); }

    SearchResult search(
        HAL& hal,
        BibleData& bible,
        const std::string& query,
        SearchFilter filter = SearchFilter::All,
        uint8_t current_book = 0,
        size_t max_hits = 60
    );

private:
    struct DictEntry {
        char word[16];
        uint32_t postings_offset;
        uint16_t df;
    };

    bool loaded_ = false;
    std::string path_;
    uint32_t postings_base_ = 0;
    std::vector<DictEntry> dict_; // ~12,676 * 24B = ~304 KB in PSRAM -> instant binary search!

    int findWord(const std::string& w) const;
    bool readPostings(HAL& hal, int dict_idx, std::vector<uint16_t>& out, uint32_t& sd_reads, uint32_t& sd_bytes) const;
};
