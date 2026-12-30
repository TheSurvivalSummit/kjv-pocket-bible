#include "reading_plan.h"

#ifndef ARDUINO
// Host tests only: a longer day to exercise plan paging in both orientations.
int g_kjv_test_plan_chapters = 0;
#endif

static const PlanDef kPlans[PLAN_COUNT] = {
    {"1-Year Plan", 365},
};

const PlanDef& planDef(uint8_t plan_index) {
    if (plan_index >= PLAN_COUNT) plan_index = 0;
    return kPlans[plan_index];
}

void planDayRange(uint16_t day, uint16_t days, uint16_t total_chapters,
                  uint16_t& first, uint16_t& count) {
    if (days < 1) days = 1;
    if (days > 3650) days = 3650;
    if (day < 1) day = 1;
    if (day > days) day = days;
    // 32-bit arithmetic: day * total stays below 2^28 even for the largest inputs.
    uint32_t start = ((uint32_t)(day - 1) * total_chapters) / days;
    uint32_t end   = ((uint32_t)day * total_chapters) / days;
    if (start > total_chapters) start = total_chapters;
    if (end > total_chapters) end = total_chapters;
    if (end < start) end = start;
    first = (uint16_t)start;
    count = (uint16_t)(end - start);
}

PlanDayReading getPlanDay(uint8_t plan_index, uint16_t day, const BibleData& bible) {
    PlanDayReading r;
    const PlanDef& def = planDef(plan_index);
    r.days = def.days;
    if (day < 1) day = 1;
    if (day > def.days) day = def.days;
    r.day = day;
    if (!bible.isLoaded()) return r;

    uint16_t total = bible.chapterCount();
    uint16_t first = 0, count = 0;
    planDayRange(day, def.days, total, first, count);
    r.first_chapter = first;
    r.chapter_count = count;
#ifndef ARDUINO
    if (g_kjv_test_plan_chapters > 0) {
        first = 0;
        count = (uint16_t)g_kjv_test_plan_chapters;
        r.first_chapter = first;
        r.chapter_count = count;
    }
#endif
    uint16_t listed = count < kMaxPlanChaptersPerDay ? count : kMaxPlanChaptersPerDay;
    r.chapters.reserve(listed);
    for (uint16_t i = 0; i < listed; ++i) {
        uint16_t ci = (uint16_t)(first + i);
        if (ci >= total) break;
        const ChapterInfo* info = bible.chapterByGlobalIdxSafe(ci);
        if (!info || info->book_idx >= bible.bookCount()) break;
        r.chapters.push_back({info->book_idx, info->chapter_num, 1});
    }
    return r;
}

PlanDayReading getCanonicalPlanDay(uint16_t day, const BibleData& bible) {
    return getPlanDay(0, day, bible);
}


// Curated beloved KJV verses for offline Verse of the Day
static const BibleRef VOTD_LIST[] = {
    {18, 23, 1},   // Psalm 23:1
    {42, 3, 16},   // John 3:16
    {19, 3, 5},    // Proverbs 3:5
    {22, 40, 31},  // Isaiah 40:31
    {49, 4, 13},   // Philippians 4:13
    {44, 8, 28},   // Romans 8:28
    {23, 29, 11},  // Jeremiah 29:11
    {18, 119, 105},// Psalm 119:105
    {39, 11, 28},  // Matthew 11:28
    {42, 14, 6},   // John 14:6
    {18, 46, 1},   // Psalm 46:1
    {22, 41, 10},  // Isaiah 41:10
    {45, 13, 13},  // 1 Corinthians 13:13
    {5, 1, 9},     // Joshua 1:9
    {18, 27, 1},   // Psalm 27:1
    {44, 12, 2},   // Romans 12:2
    {48, 2, 8},    // Ephesians 2:8
    {49, 4, 6},    // Philippians 4:6
    {18, 121, 1},  // Psalm 121:1
    {39, 6, 33},   // Matthew 6:33
    {42, 1, 1},    // John 1:1
    {42, 14, 27},  // John 14:27
    {44, 8, 38},   // Romans 8:38
    {57, 11, 1},   // Hebrews 11:1
    {18, 34, 8},   // Psalm 34:8
    {18, 91, 1},   // Psalm 91:1
    {19, 16, 3},   // Proverbs 16:3
    {22, 26, 3},   // Isaiah 26:3
    {24, 3, 22},   // Lamentations 3:22
    {39, 5, 14},   // Matthew 5:14
    {47, 5, 22},   // Galatians 5:22
    {57, 12, 2},   // Hebrews 12:2
    {58, 1, 5},    // James 1:5
    {59, 5, 7},    // 1 Peter 5:7
    {61, 4, 8},    // 1 John 4:8
    {65, 21, 4},   // Revelation 21:4
};

BibleRef getVerseOfTheDay(int day_of_year, uint32_t fallback_seed) {
    constexpr size_t N = sizeof(VOTD_LIST) / sizeof(VOTD_LIST[0]);
    if (day_of_year >= 1 && day_of_year <= 366) {
        return VOTD_LIST[(size_t)(day_of_year - 1) % N];
    }
    return VOTD_LIST[fallback_seed % N];
}
