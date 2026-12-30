#include "search_engine.h"
#include <algorithm>
#include <cctype>
#include <cstring>

static uint16_t rd16(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool SearchEngine::load(HAL& hal, const char* path) {
    loaded_ = false;
    path_ = path;
    dict_.clear();
    if (!hal.sdReady()) return false;
    if (!hal.fileExists(path) && std::strcmp(path, "/kjv/kjv.idx") == 0 && hal.fileExists("/kjv.idx")) {
        path = "/kjv.idx";
    }
    if (!hal.fileExists(path)) return false;

    uint8_t hdr[24];
    if (!hal.readFileRange(path, 0, hdr, 24)) return false;
    if (std::memcmp(hdr, "KJI1", 4) != 0) return false;

    uint16_t ver = rd16(hdr + 4);
    uint16_t wcnt = rd16(hdr + 6);
    uint32_t dict_off = rd32(hdr + 8);
    uint32_t post_off = rd32(hdr + 12);
    if (ver != 1 || wcnt == 0) return false;

    std::vector<uint8_t> dbuf(wcnt * 24);
    if (!hal.readFileRange(path, dict_off, dbuf.data(), dbuf.size())) return false;

    dict_.resize(wcnt);
    for (uint16_t i = 0; i < wcnt; ++i) {
        const uint8_t* p = dbuf.data() + i * 24;
        std::memcpy(dict_[i].word, p, 16);
        dict_[i].word[15] = '\0';
        dict_[i].postings_offset = rd32(p + 16);
        dict_[i].df = rd16(p + 20);
    }

    postings_base_ = post_off;
    loaded_ = true;
    return true;
}

int SearchEngine::findWord(const std::string& w) const {
    std::string key = w.size() > 15 ? w.substr(0, 15) : w;
    int lo = 0, hi = (int)dict_.size() - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        int cmp = std::strcmp(dict_[mid].word, key.c_str());
        if (cmp == 0) return mid;
        if (cmp < 0) lo = mid + 1;
        else hi = mid - 1;
    }
    return -1;
}

bool SearchEngine::readPostings(HAL& hal, int dict_idx, std::vector<uint16_t>& out, uint32_t& sd_reads, uint32_t& sd_bytes) const {
    const auto& de = dict_[dict_idx];
    out.resize(de.df);
    if (de.df == 0) return true;
    size_t nbytes = (size_t)de.df * 2;
    std::vector<uint8_t> raw(nbytes);
    if (!hal.readFileRange(path_.c_str(), postings_base_ + de.postings_offset, raw.data(), nbytes)) {
        out.clear();
        return false;
    }
    sd_reads++;
    sd_bytes += (uint32_t)nbytes;
    for (uint16_t i = 0; i < de.df; ++i) {
        out[i] = rd16(raw.data() + i * 2);
    }
    return true;
}

static std::vector<std::string> tokenizeStr(const std::string& s) {
    std::vector<std::string> toks;
    std::string cur;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = (unsigned char)s[i];
        if (std::isalpha(c)) {
            cur.push_back((char)std::tolower(c));
        } else if (c == '\'' && !cur.empty() && i + 1 < s.size() && std::isalpha((unsigned char)s[i + 1])) {
            cur.push_back('\'');
        } else {
            if (!cur.empty()) { toks.push_back(cur); cur.clear(); }
        }
    }
    if (!cur.empty()) toks.push_back(cur);
    return toks;
}

static bool containsPhrase(const std::string& plain_verse, const std::vector<std::string>& phrase_toks) {
    if (phrase_toks.empty()) return true;
    auto vtoks = tokenizeStr(plain_verse);
    if (vtoks.size() < phrase_toks.size()) return false;
    for (size_t i = 0; i + phrase_toks.size() <= vtoks.size(); ++i) {
        bool ok = true;
        for (size_t j = 0; j < phrase_toks.size(); ++j) {
            if (vtoks[i + j] != phrase_toks[j]) { ok = false; break; }
        }
        if (ok) return true;
    }
    return false;
}

SearchResult SearchEngine::search(
    HAL& hal,
    BibleData& bible,
    const std::string& query,
    SearchFilter filter,
    uint8_t current_book,
    size_t max_hits
) {
    SearchResult res;
    uint64_t t0 = hal.micros();
    if (!loaded_ || !bible.isLoaded() || !hal.sdReady()) return res;

    // Parse quoted phrases and standalone words
    std::vector<std::vector<std::string>> phrases;
    std::vector<std::string> all_words;

    size_t i = 0, n = query.size();
    while (i < n) {
        if (query[i] == '"') {
            size_t j = query.find('"', i + 1);
            std::string sub = (j == std::string::npos) ? query.substr(i + 1) : query.substr(i + 1, j - i - 1);
            auto ptoks = tokenizeStr(sub);
            if (!ptoks.empty()) {
                for (const auto& w : ptoks) all_words.push_back(w);
                if (ptoks.size() > 1) phrases.push_back(std::move(ptoks));
            }
            if (j == std::string::npos) break;
            i = j + 1;
        } else {
            size_t j = query.find('"', i);
            std::string sub = (j == std::string::npos) ? query.substr(i) : query.substr(i, j - i);
            auto wtoks = tokenizeStr(sub);
            for (const auto& w : wtoks) all_words.push_back(w);
            if (j == std::string::npos) break;
            i = j;
        }
    }

    if (all_words.empty()) {
        res.elapsed_us = (uint32_t)(hal.micros() - t0);
        return res;
    }

    // Deduplicate and resolve dictionary indices; sort rarest word first (smallest df) for ultra-fast intersection!
    std::vector<int> dict_ids;
    for (const auto& w : all_words) {
        int id = findWord(w);
        if (id < 0) {
            res.elapsed_us = (uint32_t)(hal.micros() - t0);
            return res; // word not in KJV -> 0 matches
        }
        if (std::find(dict_ids.begin(), dict_ids.end(), id) == dict_ids.end()) {
            dict_ids.push_back(id);
        }
    }
    std::sort(dict_ids.begin(), dict_ids.end(), [this](int a, int b) {
        return dict_[a].df < dict_[b].df;
    });

    // Intersect posting lists
    std::vector<uint16_t> candidates;
    if (!readPostings(hal, dict_ids[0], candidates, res.sd_reads, res.sd_bytes)) return res;

    for (size_t k = 1; k < dict_ids.size() && !candidates.empty(); ++k) {
        std::vector<uint16_t> next_p;
        if (!readPostings(hal, dict_ids[k], next_p, res.sd_reads, res.sd_bytes)) return res;
        std::vector<uint16_t> inter;
        inter.reserve(std::min(candidates.size(), next_p.size()));
        size_t a = 0, b = 0;
        while (a < candidates.size() && b < next_p.size()) {
            if (candidates[a] == next_p[b]) {
                inter.push_back(candidates[a]);
                ++a; ++b;
            } else if (candidates[a] < next_p[b]) {
                ++a;
            } else {
                ++b;
            }
        }
        candidates.swap(inter);
    }

    // Apply book/testament filter + optional phrase verification
    uint32_t scanned = 0;
    for (uint16_t vid : candidates) {
        if ((++scanned & 63u) == 0) hal.serviceWatchdog();
        VerseMeta vm;
        if (!bible.loadVerseMeta(hal, vid, vm)) continue;
        if (filter == SearchFilter::OldTestament && vm.book_idx >= 39) continue;
        if (filter == SearchFilter::NewTestament && vm.book_idx < 39) continue;
        if (filter == SearchFilter::CurrentBook && vm.book_idx != current_book) continue;

        if (!phrases.empty()) {
            Verse v;
            if (!bible.loadVerseById(hal, vid, v)) continue;
            res.sd_reads++;
            res.sd_bytes += vm.text_len;
            std::string plain = BibleData::stripMarkup(v.text);
            bool ok = true;
            for (const auto& ph : phrases) {
                if (!containsPhrase(plain, ph)) { ok = false; break; }
            }
            if (!ok) continue;
            res.total_matches++;
            if (vm.book_idx < 66) res.book_counts[vm.book_idx]++;
            if (res.hits.size() < max_hits) {
                res.hits.push_back({vid, vm.book_idx, vm.chapter_num, vm.verse_num, std::move(plain)});
            }
        } else {
            res.total_matches++;
            if (vm.book_idx < 66) res.book_counts[vm.book_idx]++;
            if (res.hits.size() < max_hits) {
                Verse v;
                if (bible.loadVerseById(hal, vid, v)) {
                    res.sd_reads++;
                    res.sd_bytes += vm.text_len;
                    res.hits.push_back({vid, vm.book_idx, vm.chapter_num, vm.verse_num, BibleData::stripMarkup(v.text)});
                }
            }
        }
    }

    res.elapsed_us = (uint32_t)(hal.micros() - t0);
    return res;
}
