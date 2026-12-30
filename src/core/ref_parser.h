#pragma once
#include <string>
#include "bible_data.h"

struct ParsedRef {
    bool valid = false;
    BibleRef ref;
};

// Forgiving Bible reference parser:
// Accepts "jn 3 16", "John 3:16", "1 cor 13", "ps23", "1jn 4:8", "song 2 1", "rev 21:4", etc.
ParsedRef parseReference(const std::string& input, const BibleData& bible);
