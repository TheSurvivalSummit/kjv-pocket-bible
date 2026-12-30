#pragma once
#include <cstdint>
#include <vector>
#include "bible_data.h"

// Reading plans. The device ships one plan, the 1-Year Canonical Plan, which
// spreads all 1,189 chapters over 365 days. The plan table makes it possible to
// add other lengths later without changing the day arithmetic.
struct PlanDef {
    const char* name;
    uint16_t days;       // 1..3650
};

static constexpr uint8_t PLAN_COUNT = 1;
const PlanDef& planDef(uint8_t plan_index);   // out-of-range indexes return plan 0

struct PlanDayReading {
    uint16_t day = 1;               // 1..days
    uint16_t days = 365;            // length of the plan
    uint16_t first_chapter = 0;     // global chapter index of the first chapter
    uint16_t chapter_count = 0;     // chapters to read on this day
    std::vector<BibleRef> chapters; // one entry per chapter (bounded by kMaxPlanChaptersPerDay)
};

// Hard cap on chapters listed for one day. Even a 1-day plan (all 1,189 chapters)
// is paged instead of being built into one giant list.
static constexpr uint16_t kMaxPlanChaptersPerDay = 64;

// Day arithmetic for any plan length. day is clamped to 1..days, days to 1..3650.
// Returns the global chapter range [first, first + count) for that day.
void planDayRange(uint16_t day, uint16_t days, uint16_t total_chapters,
                  uint16_t& first, uint16_t& count);

PlanDayReading getPlanDay(uint8_t plan_index, uint16_t day, const BibleData& bible);

// 1-Year Canonical Plan: evenly distributes all 1,189 chapters across 365 days
PlanDayReading getCanonicalPlanDay(uint16_t day, const BibleData& bible);

// Offline Verse of the Day: deterministic by day-of-year (1..366) or seed
BibleRef getVerseOfTheDay(int day_of_year, uint32_t fallback_seed);
