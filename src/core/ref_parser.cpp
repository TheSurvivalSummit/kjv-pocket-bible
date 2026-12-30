#include "ref_parser.h"
#include <cctype>
#include <cstring>
#include <vector>

struct Alias {
    const char* key;
    uint8_t book;
};

// Normalized lowercase alphanumeric (spaces stripped) aliases
static const Alias ALIASES[] = {
    {"gen",0},{"ge",0},{"gn",0},{"genesis",0},
    {"exo",1},{"ex",1},{"exod",1},{"exodus",1},
    {"lev",2},{"le",2},{"lv",2},{"leviticus",2},
    {"num",3},{"nu",3},{"nm",3},{"nb",3},{"numbers",3},
    {"deut",4},{"deu",4},{"dt",4},{"de",4},{"deuteronomy",4},
    {"josh",5},{"jos",5},{"jsh",5},{"joshua",5},
    {"judg",6},{"jdg",6},{"jg",6},{"jdgs",6},{"judges",6},
    {"ruth",7},{"rut",7},{"rth",7},{"ru",7},
    {"1sam",8},{"1sa",8},{"1sm",8},{"1s",8},{"1samuel",8},{"isam",8},{"firstsamuel",8},
    {"2sam",9},{"2sa",9},{"2sm",9},{"2s",9},{"2samuel",9},{"iisam",9},{"secondsamuel",9},
    {"1kgs",10},{"1ki",10},{"1k",10},{"1king",10},{"1kings",10},{"ikings",10},
    {"2kgs",11},{"2ki",11},{"2k",11},{"2king",11},{"2kings",11},{"iikings",11},
    {"1chr",12},{"1ch",12},{"1chron",12},{"1chronicles",12},
    {"2chr",13},{"2ch",13},{"2chron",13},{"2chronicles",13},
    {"ezra",14},{"ezr",14},
    {"neh",15},{"ne",15},{"nehemiah",15},
    {"esth",16},{"est",16},{"es",16},{"esther",16},
    {"job",17},{"jb",17},
    {"ps",18},{"psa",18},{"psm",18},{"pss",18},{"psalm",18},{"psalms",18},
    {"prov",19},{"pro",19},{"pr",19},{"prv",19},{"proverbs",19},
    {"eccl",20},{"ecc",20},{"ec",20},{"eccles",20},{"ecclesiastes",20},
    {"song",21},{"sos",21},{"so",21},{"sng",21},{"sol",21},{"songofsolomon",21},{"songofsongs",21},{"cant",21},
    {"isa",22},{"is",22},{"isaiah",22},
    {"jer",23},{"je",23},{"jr",23},{"jeremiah",23},
    {"lam",24},{"la",24},{"lamentations",24},
    {"ezek",25},{"eze",25},{"ezk",25},{"ezekiel",25},
    {"dan",26},{"da",26},{"dn",26},{"daniel",26},
    {"hos",27},{"ho",27},{"hosea",27},
    {"joel",28},{"joe",28},{"jl",28},{"jol",28},
    {"amos",29},{"amo",29},{"am",29},
    {"obad",30},{"oba",30},{"ob",30},{"obadiah",30},
    {"jonah",31},{"jon",31},{"jnh",31},
    {"mic",32},{"mi",32},{"micah",32},
    {"nah",33},{"na",33},{"nam",33},{"nahum",33},
    {"hab",34},{"hb",34},{"habakkuk",34},
    {"zeph",35},{"zep",35},{"zp",35},{"zephaniah",35},
    {"hag",36},{"hg",36},{"haggai",36},
    {"zech",37},{"zec",37},{"zc",37},{"zechariah",37},
    {"mal",38},{"ml",38},{"malachi",38},
    {"matt",39},{"mat",39},{"mt",39},{"matthew",39},
    {"mark",40},{"mrk",40},{"mk",40},{"mr",40},
    {"luke",41},{"luk",41},{"lk",41},{"lu",41},
    {"john",42},{"jhn",42},{"jn",42},{"joh",42},
    {"acts",43},{"act",43},{"ac",43},
    {"rom",44},{"ro",44},{"rm",44},{"romans",44},
    {"1cor",45},{"1co",45},{"1corinthians",45},{"icor",45},
    {"2cor",46},{"2co",46},{"2corinthians",46},{"iicor",46},
    {"gal",47},{"ga",47},{"galatians",47},
    {"eph",48},{"ep",48},{"ephes",48},{"ephesians",48},
    {"phil",49},{"php",49},{"pp",49},{"philippians",49},
    {"col",50},{"co",50},{"colossians",50},
    {"1thes",51},{"1thess",51},{"1th",51},{"1thessalonians",51},
    {"2thes",52},{"2thess",52},{"2th",52},{"2thessalonians",52},
    {"1tim",53},{"1ti",53},{"1tm",53},{"1timothy",53},
    {"2tim",54},{"2ti",54},{"2tm",54},{"2timothy",54},
    {"titus",55},{"tit",55},{"ti",55},
    {"phlm",56},{"phm",56},{"philem",56},{"philemon",56},
    {"heb",57},{"he",57},{"hebrews",57},
    {"jas",58},{"jam",58},{"jm",58},{"james",58},
    {"1pet",59},{"1pe",59},{"1pt",59},{"1p",59},{"1peter",59},
    {"2pet",60},{"2pe",60},{"2pt",60},{"2p",60},{"2peter",60},
    {"1john",61},{"1jn",61},{"1jhn",61},{"1jo",61},{"1j",61},
    {"2john",62},{"2jn",62},{"2jhn",62},{"2jo",62},{"2j",62},
    {"3john",63},{"3jn",63},{"3jhn",63},{"3jo",63},{"3j",63},
    {"jude",64},{"jud",64},{"jd",64},
    {"rev",65},{"re",65},{"rv",65},{"revelation",65},{"revelations",65}
};

static int matchBook(const std::string& norm) {
    if (norm.empty()) return -1;
    // Exact alias match first
    for (const auto& a : ALIASES) {
        if (norm == a.key) return a.book;
    }
    // Unique prefix match (at least 2 chars)
    if (norm.size() >= 2) {
        int found = -1;
        for (const auto& a : ALIASES) {
            if (std::strncmp(a.key, norm.c_str(), norm.size()) == 0) {
                if (found == -1) found = a.book;
                else if (found != a.book) return -1; // ambiguous
            }
        }
        return found;
    }
    return -1;
}

ParsedRef parseReference(const std::string& input, const BibleData& bible) {
    ParsedRef res;
    if (!bible.isLoaded()) return res;

    // Trim leading/trailing whitespace
    size_t i = 0, n = input.size();
    while (i < n && std::isspace((unsigned char)input[i])) ++i;
    if (i >= n) return res;

    // Extract book part: optional leading digit ('1','2','3') + letters/spaces until chapter digits start
    std::string book_norm;
    if (input[i] == '1' || input[i] == '2' || input[i] == '3') {
        book_norm.push_back(input[i++]);
        while (i < n && std::isspace((unsigned char)input[i])) ++i;
    }

    // Collect letters (and skip spaces/dots between book words like "song of sol")
    bool saw_letter = false;
    while (i < n) {
        unsigned char c = (unsigned char)input[i];
        if (std::isalpha(c)) {
            book_norm.push_back((char)std::tolower(c));
            saw_letter = true;
            ++i;
        } else if ((std::isspace(c) || c == '.') && saw_letter) {
            // Peek ahead: if next non-space is a digit, book part ends!
            size_t j = i;
            while (j < n && (std::isspace((unsigned char)input[j]) || input[j] == '.')) ++j;
            if (j < n && std::isdigit((unsigned char)input[j])) {
                i = j;
                break;
            }
            ++i;
        } else {
            break;
        }
    }

    if (!saw_letter) return res;
    int b_idx = matchBook(book_norm);
    if (b_idx < 0 || b_idx >= bible.bookCount()) return res;

    // Parse remaining numbers: chapter and optional verse
    std::vector<int> nums;
    while (i < n) {
        while (i < n && !std::isdigit((unsigned char)input[i])) {
            unsigned char c = (unsigned char)input[i];
            if (c == ':' || c == ' ' || c == '.' || c == ',' || c == '-' || c == ';') {
                ++i;
            } else {
                return res; // unexpected garbage
            }
        }
        if (i >= n) break;
        int val = 0;
        while (i < n && std::isdigit((unsigned char)input[i])) {
            val = val * 10 + (input[i] - '0');
            if (val > 999) return res;
            ++i;
        }
        nums.push_back(val);
        if (nums.size() >= 2) break;
    }

    const auto& bi = bible.book((uint8_t)b_idx);
    int ch = 1;
    int vs = 1;

    if (nums.empty()) {
        // Just a book name like "psalms" or "john" -> chapter 1, verse 1
        ch = 1;
        vs = 1;
    } else if (nums.size() == 1) {
        // Single-chapter books (Obadiah, Philemon, 2 John, 3 John, Jude): "jude 24" -> ch 1, v 24!
        if (bi.chapter_count == 1) {
            ch = 1;
            vs = nums[0];
        } else {
            ch = nums[0];
            vs = 1;
        }
    } else {
        ch = nums[0];
        vs = nums[1];
    }

    if (ch < 1 || ch > bi.chapter_count) return res;
    const auto& ci = bible.chapterInfo((uint8_t)b_idx, (uint8_t)ch);
    if (vs < 1 || vs > ci.verse_count) return res;

    res.valid = true;
    res.ref.book = (uint8_t)b_idx;
    res.ref.chapter = (uint8_t)ch;
    res.ref.verse = (uint8_t)vs;
    return res;
}
