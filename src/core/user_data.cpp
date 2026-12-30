#include "user_data.h"
#include <algorithm>
#include <cstring>

static uint32_t crc32(const uint8_t* data, size_t len) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        c ^= data[i];
        for (int b = 0; b < 8; ++b) {
            c = (c & 1) ? ((c >> 1) ^ 0xEDB88320u) : (c >> 1);
        }
    }
    return c ^ 0xFFFFFFFFu;
}

static void wr16(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back((uint8_t)(v & 0xFF));
    buf.push_back((uint8_t)((v >> 8) & 0xFF));
}
static void wr32(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back((uint8_t)(v & 0xFF));
    buf.push_back((uint8_t)((v >> 8) & 0xFF));
    buf.push_back((uint8_t)((v >> 16) & 0xFF));
    buf.push_back((uint8_t)((v >> 24) & 0xFF));
}
static uint16_t rd16(const uint8_t* p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

bool UserData::save(HAL& hal, const char* path) const {
    if (!hal.sdReady()) return false;
    std::vector<uint8_t> buf;
    buf.reserve(512);
    // Magic + Version + placeholder CRC32
    const char magic[4] = {'K','J','U','1'};
    buf.insert(buf.end(), magic, magic + 4);
    wr32(buf, 0); // CRC placeholder at offset 4

    // Settings & state
    buf.push_back((uint8_t)settings.theme);
    buf.push_back(settings.font_size);
    buf.push_back(settings.red_letter ? 1 : 0);
    buf.push_back(settings.landscape ? 1 : 0);
    buf.push_back(settings.brightness);
    buf.push_back(settings.auto_dim_sec);
    wr16(buf, settings.sleep_sec);

    buf.push_back(last_pos.book);
    buf.push_back(last_pos.chapter);
    buf.push_back(last_pos.verse);
    wr16(buf, plan_day);
    buf.insert(buf.end(), plan_done, plan_done + sizeof(plan_done));

    // Bookmarks
    uint16_t nb = (uint16_t)std::min<size_t>(bookmarks.size(), 200);
    wr16(buf, nb);
    for (uint16_t i = 0; i < nb; ++i) {
        buf.push_back(bookmarks[i].book);
        buf.push_back(bookmarks[i].chapter);
        buf.push_back(bookmarks[i].verse);
    }

    // Highlights
    uint16_t nh = (uint16_t)std::min<size_t>(highlights.size(), 500);
    wr16(buf, nh);
    for (uint16_t i = 0; i < nh; ++i) {
        buf.push_back(highlights[i].ref.book);
        buf.push_back(highlights[i].ref.chapter);
        buf.push_back(highlights[i].ref.verse);
        buf.push_back((uint8_t)highlights[i].color);
    }

    // Notes
    uint16_t nn = (uint16_t)std::min<size_t>(notes.size(), 200);
    wr16(buf, nn);
    for (uint16_t i = 0; i < nn; ++i) {
        buf.push_back(notes[i].ref.book);
        buf.push_back(notes[i].ref.chapter);
        buf.push_back(notes[i].ref.verse);
        uint16_t len = (uint16_t)std::min<size_t>(notes[i].text.size(), 240);
        wr16(buf, len);
        buf.insert(buf.end(), notes[i].text.begin(), notes[i].text.begin() + len);
    }

    // History
    uint16_t nhist = (uint16_t)std::min<size_t>(history.size(), 12);
    wr16(buf, nhist);
    for (uint16_t i = 0; i < nhist; ++i) {
        buf.push_back(history[i].book);
        buf.push_back(history[i].chapter);
        buf.push_back(history[i].verse);
    }

    uint32_t c = crc32(buf.data() + 8, buf.size() - 8);
    buf[4] = (uint8_t)(c & 0xFF);
    buf[5] = (uint8_t)((c >> 8) & 0xFF);
    buf[6] = (uint8_t)((c >> 16) & 0xFF);
    buf[7] = (uint8_t)((c >> 24) & 0xFF);

    return hal.writeFileAtomic(path, buf.data(), buf.size());
}

bool UserData::load(HAL& hal, const char* path) {
    if (!hal.sdReady() || !hal.fileExists(path)) return false;
    size_t sz = hal.fileSize(path);
    if (sz < 70 || sz > 65536) return false;

    std::vector<uint8_t> buf(sz);
    if (!hal.readFileRange(path, 0, buf.data(), sz)) return false;
    if (std::memcmp(buf.data(), "KJU1", 4) != 0) return false;
    uint32_t stored_crc = rd32(buf.data() + 4);
    if (crc32(buf.data() + 8, sz - 8) != stored_crc) return false;

    size_t pos = 8;
    auto need = [&](size_t k) { return pos + k <= sz; };
    if (!need(8 + 5 + sizeof(plan_done))) return false;

    settings.theme = (ThemeId)std::min<uint8_t>(buf[pos++], 2);
    settings.font_size = std::min<uint8_t>(buf[pos++], 3);
    settings.red_letter = buf[pos++] != 0;
    settings.landscape = buf[pos++] != 0;
    settings.brightness = std::max<uint8_t>(10, std::min<uint8_t>(buf[pos++], 100));
    settings.auto_dim_sec = buf[pos++];
    if (settings.auto_dim_sec != 0 && settings.auto_dim_sec != 30 &&
        settings.auto_dim_sec != 45 && settings.auto_dim_sec != 60) {
        settings.auto_dim_sec = 45;
    }
    settings.sleep_sec = rd16(buf.data() + pos); pos += 2;
    if (settings.sleep_sec != 0 && settings.sleep_sec != 60 &&
        settings.sleep_sec != 180 && settings.sleep_sec != 300) {
        settings.sleep_sec = 180;
    }

    last_pos.book = std::min<uint8_t>(buf[pos++], 65);
    last_pos.chapter = std::max<uint8_t>(1, buf[pos++]);
    last_pos.verse = std::max<uint8_t>(1, buf[pos++]);
    plan_day = std::max<uint16_t>(1, std::min<uint16_t>(rd16(buf.data() + pos), 365)); pos += 2;
    std::memcpy(plan_done, buf.data() + pos, sizeof(plan_done)); pos += sizeof(plan_done);

    bookmarks.clear();
    highlights.clear();
    notes.clear();
    history.clear();

    if (!need(2)) return true;
    uint16_t nb = rd16(buf.data() + pos); pos += 2;
    for (uint16_t i = 0; i < nb && need(3); ++i) {
        BibleRef r{buf[pos], buf[pos+1], buf[pos+2]}; pos += 3;
        bookmarks.push_back(r);
    }

    if (!need(2)) return true;
    uint16_t nh = rd16(buf.data() + pos); pos += 2;
    for (uint16_t i = 0; i < nh && need(4); ++i) {
        HighlightEntry h{{buf[pos], buf[pos+1], buf[pos+2]}, (HighlightColor)buf[pos+3]}; pos += 4;
        highlights.push_back(h);
    }

    if (!need(2)) return true;
    uint16_t nn = rd16(buf.data() + pos); pos += 2;
    for (uint16_t i = 0; i < nn && need(5); ++i) {
        BibleRef r{buf[pos], buf[pos+1], buf[pos+2]}; pos += 3;
        uint16_t len = rd16(buf.data() + pos); pos += 2;
        if (!need(len)) break;
        std::string txt((const char*)(buf.data() + pos), len); pos += len;
        notes.push_back({r, std::move(txt)});
    }

    if (!need(2)) return true;
    uint16_t nhist = rd16(buf.data() + pos); pos += 2;
    for (uint16_t i = 0; i < nhist && need(3); ++i) {
        history.push_back({buf[pos], buf[pos+1], buf[pos+2]}); pos += 3;
    }
    history_cursor = history.empty() ? -1 : (int)history.size() - 1;
    // Saved references are only bytes; keep them inside the 66 books so no
    // screen can index past the book table.
    auto clampSaved = [](BibleRef& r) {
        if (r.book > 65) r.book = 0;
        if (r.chapter < 1) r.chapter = 1;
        if (r.verse < 1) r.verse = 1;
    };
    clampSaved(last_pos);
    for (auto& r : bookmarks) clampSaved(r);
    for (auto& h : highlights) {
        clampSaved(h.ref);
        if ((uint8_t)h.color > 4) h.color = HighlightColor::None;
    }
    for (auto& n : notes) clampSaved(n.ref);
    for (auto& r : history) clampSaved(r);
    return true;
}

bool UserData::isBookmarked(const BibleRef& ref) const {
    return std::find(bookmarks.begin(), bookmarks.end(), ref) != bookmarks.end();
}

void UserData::toggleBookmark(const BibleRef& ref) {
    auto it = std::find(bookmarks.begin(), bookmarks.end(), ref);
    if (it != bookmarks.end()) bookmarks.erase(it);
    else bookmarks.insert(bookmarks.begin(), ref);
}

HighlightColor UserData::getHighlight(const BibleRef& ref) const {
    for (const auto& h : highlights) {
        if (h.ref == ref) return h.color;
    }
    return HighlightColor::None;
}

void UserData::setHighlight(const BibleRef& ref, HighlightColor color) {
    for (auto it = highlights.begin(); it != highlights.end(); ++it) {
        if (it->ref == ref) {
            if (color == HighlightColor::None) highlights.erase(it);
            else it->color = color;
            return;
        }
    }
    if (color != HighlightColor::None) {
        highlights.insert(highlights.begin(), {ref, color});
    }
}

std::string UserData::getNote(const BibleRef& ref) const {
    for (const auto& n : notes) {
        if (n.ref == ref) return n.text;
    }
    return "";
}

void UserData::setNote(const BibleRef& ref, const std::string& text) {
    for (auto it = notes.begin(); it != notes.end(); ++it) {
        if (it->ref == ref) {
            if (text.empty()) notes.erase(it);
            else it->text = text;
            return;
        }
    }
    if (!text.empty()) {
        notes.insert(notes.begin(), {ref, text});
    }
}

void UserData::pushHistory(const BibleRef& ref) {
    if (history_cursor >= 0 && history_cursor < (int)history.size() && history[history_cursor] == ref) {
        return;
    }
    if (history_cursor + 1 < (int)history.size()) {
        history.resize(history_cursor + 1);
    }
    history.push_back(ref);
    if (history.size() > 12) {
        history.erase(history.begin());
    }
    history_cursor = (int)history.size() - 1;
}

bool UserData::canGoBack() const { return history_cursor > 0; }
bool UserData::canGoForward() const { return history_cursor >= 0 && history_cursor + 1 < (int)history.size(); }

BibleRef UserData::goBack() {
    if (canGoBack()) history_cursor--;
    return history[history_cursor];
}

BibleRef UserData::goForward() {
    if (canGoForward()) history_cursor++;
    return history[history_cursor];
}

bool UserData::isPlanDayDone(uint16_t day) const {
    if (day < 1 || day > 365) return false;
    uint16_t idx = day - 1;
    return (plan_done[idx / 8] & (1u << (idx % 8))) != 0;
}

void UserData::togglePlanDay(uint16_t day) {
    if (day < 1 || day > 365) return;
    uint16_t idx = day - 1;
    plan_done[idx / 8] ^= (uint8_t)(1u << (idx % 8));
}

uint16_t UserData::planCompletedCount() const {
    uint16_t cnt = 0;
    for (uint16_t d = 1; d <= 365; ++d) {
        if (isPlanDayDone(d)) cnt++;
    }
    return cnt;
}
