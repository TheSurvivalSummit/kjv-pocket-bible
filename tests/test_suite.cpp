#include "../src/platform/hal_sim.h"
#include "../src/core/bible_data.h"
#include "../src/core/ref_parser.h"
#include "../src/core/search_engine.h"
#include "../src/ui/app.h"
#include "update_tests.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <random>
#include <string>
#include <vector>
#include <filesystem>
#include <unistd.h>

static int g_failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); g_failures++; } } while (0)

// Minimal JSON string extractor for spot_check_verses.json (no external JSON lib needed)
struct SpotVerse {
    int book_idx;
    int chapter;
    int verse;
    std::string plain;
};

static std::vector<SpotVerse> loadSpotChecks(const std::string& path) {
    std::ifstream ifs(path);
    std::string s((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    std::vector<SpotVerse> out;
    size_t pos = 0;
    while ((pos = s.find("\"book_idx\":", pos)) != std::string::npos) {
        SpotVerse sv{};
        sv.book_idx = std::atoi(s.c_str() + pos + 11);
        size_t cp = s.find("\"chapter\":", pos);
        sv.chapter = std::atoi(s.c_str() + cp + 10);
        size_t vp = s.find("\"verse\":", cp);
        sv.verse = std::atoi(s.c_str() + vp + 8);
        size_t pp = s.find("\"plain\": \"", vp);
        size_t pe = pp + 10;
        std::string txt;
        while (pe < s.size() && s[pe] != '"') {
            if (s[pe] == '\\' && pe + 1 < s.size()) {
                pe++;
                txt.push_back(s[pe]);
            } else {
                txt.push_back(s[pe]);
            }
            pe++;
        }
        sv.plain = txt;
        out.push_back(sv);
        pos = pe;
    }
    return out;
}

#include "touch_hw_tests.h"

std::string g_project_root;
std::string g_test_tmp;
#include "plan_safety_tests.h"
#include "release_116_tests.h"
#include "screen_power_118_tests.h"
#include "touch_writes_118_tests.h"
#include "hold_119_tests.h"
#include "tap_latency_119_tests.h"
#include "delayed_bounce_119_tests.h"
#include "power_off_1110_tests.h"

static bool isProjectRoot(const std::filesystem::path& d) {
    std::error_code ec;
    return std::filesystem::exists(d / "platformio.ini", ec) &&
           std::filesystem::exists(d / "sd" / "kjv" / "kjv.bin", ec);
}
static std::string searchUp(std::filesystem::path d) {
    std::error_code ec;
    if (d.empty()) return "";
    d = std::filesystem::absolute(d, ec);
    while (!d.empty()) {
        if (isProjectRoot(d)) return d.lexically_normal().string();
        auto parent = d.parent_path();
        if (parent == d) break;
        d = parent;
    }
    return "";
}
// Find the project from the current directory, the executable, or this source file.
static std::string findProjectRoot() {
    std::error_code ec;
    if (const char* env = std::getenv("KJV_PROJECT_ROOT")) {
        if (isProjectRoot(env)) return std::filesystem::absolute(env).lexically_normal().string();
    }
    std::string r;
#ifdef KJV_BUILD_ROOT
    if (isProjectRoot(KJV_BUILD_ROOT)) return std::filesystem::absolute(KJV_BUILD_ROOT).lexically_normal().string();
#endif
    r = searchUp(std::filesystem::current_path(ec));
    if (!r.empty()) return r;
    auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec) { r = searchUp(exe.parent_path()); if (!r.empty()) return r; }
    ec.clear();
    r = searchUp(std::filesystem::absolute(__FILE__, ec).parent_path());
    if (!r.empty()) return r;
    std::fprintf(stderr, "Could not find the project root. Run from the project folder or set KJV_PROJECT_ROOT.\n");
    std::exit(1);
}
struct TestTempDir {
    std::filesystem::path path;
    TestTempDir() {
        std::string t = (std::filesystem::temp_directory_path() / "kjv-tests-XXXXXX").string();
        std::vector<char> b(t.begin(), t.end());
        b.push_back('\0');
        if (!mkdtemp(b.data())) { std::perror("mkdtemp"); std::exit(1); }
        path = b.data();
    }
    ~TestTempDir() { std::error_code ec; std::filesystem::remove_all(path, ec); }
};

int main() {
    TestTempDir temp_dir;
    g_project_root = findProjectRoot();
    g_test_tmp = temp_dir.path.string();
    const std::string sd_root = g_project_root + "/sd";
    SimHAL hal(sd_root, true);

    // =========================================================================
    // 1. Text Integrity Tests (66 books, 1,189 chapters, 31,102 verses + 20 verbatim)
    // =========================================================================
    BibleData bible;
    CHECK(bible.load(hal), "BibleData::load must succeed");
    CHECK(bible.bookCount() == 66, "Book count must be 66");
    CHECK(bible.chapterCount() == 1189, "Chapter count must be 1,189");
    CHECK(bible.verseCount() == 31102, "Verse count must be 31,102");

    auto spots = loadSpotChecks((g_project_root + "/tests/spot_check_verses.json"));
    CHECK(spots.size() == 20, "Spot check JSON must have 20 famous verses");
    int spot_ok = 0;
    for (const auto& sv : spots) {
        BibleRef ref{(uint8_t)sv.book_idx, (uint8_t)sv.chapter, (uint8_t)sv.verse};
        Verse v;
        bool ok = bible.loadVerseById(hal, bible.refToVerseId(ref), v);
        std::string plain = BibleData::stripMarkup(v.text);
        if (ok && plain == sv.plain) {
            spot_ok++;
        } else {
            std::fprintf(stderr, "MISMATCH %d %d:%d\n  got: %s\n  exp: %s\n",
                         sv.book_idx, sv.chapter, sv.verse, plain.c_str(), sv.plain.c_str());
            g_failures++;
        }
    }
    std::printf("[PASS] Text integrity: 66 books, 1,189 chapters, 31,102 verses, %d/20 famous verses verbatim\n", spot_ok);

    // Verify red-letter on John 3:16 and italics on Psalm 23:1
    {
        Verse j316, p231;
        bible.loadVerseById(hal, bible.refToVerseId({42, 3, 16}), j316);
        bible.loadVerseById(hal, bible.refToVerseId({18, 23, 1}), p231);
        CHECK(j316.text.find((char)CTRL_RED_ON) != std::string::npos, "John 3:16 must have red-letter markup");
        CHECK(p231.text.find((char)CTRL_ITAL_ON) != std::string::npos, "Psalm 23:1 must have italic markup");
    }

    // =========================================================================
    // 2. Reference Parser Tests (30+ forgiving cases)
    // =========================================================================
    struct RefCase { const char* in; bool valid; uint8_t b; uint8_t c; uint8_t v; };
    RefCase rcases[] = {
        {"jn 3 16",       true, 42, 3, 16},
        {"John 3:16",     true, 42, 3, 16},
        {"1 cor 13",      true, 45, 13, 1},
        {"1cor 13:13",    true, 45, 13, 13},
        {"ps23",          true, 18, 23, 1},
        {"ps 23 4",       true, 18, 23, 4},
        {"Psalms 119:105",true, 18, 119, 105},
        {"gen 1:1",       true, 0, 1, 1},
        {"rev 21:4",      true, 65, 21, 4},
        {"rev 22 21",     true, 65, 22, 21},
        {"song 2:1",      true, 21, 2, 1},
        {"1jn 4:8",       true, 61, 4, 8},
        {"2 tim 3 16",    true, 54, 3, 16},
        {"phil 4:13",     true, 49, 4, 13},
        {"rom 8 28",      true, 44, 8, 28},
        {"jude 24",       true, 64, 1, 24},
        {"phlm 1",        true, 56, 1, 1},
        {"obad 3",        true, 30, 1, 3},
        {"matt 5:3",      true, 39, 5, 3},
        {"isa 40:31",     true, 22, 40, 31},
        {"ex 20:3",       true, 1, 20, 3},
        {"1 sam 17 45",   true, 8, 17, 45},
        {"2 chr 7:14",    true, 13, 7, 14},
        {"heb 11:1",      true, 57, 11, 1},
        {"jas 1 5",       true, 58, 1, 5},
        {"",              false, 0, 0, 0},
        {"notabook 1:1",  false, 0, 0, 0},
        {"jn 99 1",       false, 0, 0, 0},
        {"jn 3 99",       false, 0, 0, 0},
        {"gen 0:1",       false, 0, 0, 0},
    };
    int rpass = 0;
    for (const auto& rc : rcases) {
        auto pr = parseReference(rc.in, bible);
        bool match = (pr.valid == rc.valid) && (!rc.valid || (pr.ref.book == rc.b && pr.ref.chapter == rc.c && pr.ref.verse == rc.v));
        if (match) rpass++;
        else {
            std::fprintf(stderr, "REF FAIL '%s': got valid=%d %u %u:%u\n", rc.in, pr.valid, pr.ref.book, pr.ref.chapter, pr.ref.verse);
            g_failures++;
        }
    }
    std::printf("[PASS] Reference parser: %d/%zu cases passed\n", rpass, sizeof(rcases) / sizeof(rcases[0]));

    // =========================================================================
    // 3. Search Correctness & Benchmarks
    // =========================================================================
    SearchEngine se;
    CHECK(se.load(hal), "SearchEngine::load must succeed");
    CHECK(se.wordCount() > 12000, "Dictionary must have >12,000 unique KJV words");

    auto bench = [&](const char* q, SearchFilter f, uint8_t cur_book, uint32_t min_expected) {
        // Warm run + measured average of 5 runs
        SearchResult r;
        uint64_t total_us = 0;
        for (int i = 0; i < 5; ++i) {
            r = se.search(hal, bible, q, f, cur_book, 60);
            total_us += r.elapsed_us;
        }
        double avg_ms = (total_us / 5.0) / 1000.0;
        // ESP32-S3 4-bit SD_MMC conservative estimate: ~1.2 ms per random SD read + ~0.1 ms per KB + ~2 ms CPU
        double est_esp_ms = r.sd_reads * 1.2 + (r.sd_bytes / 1024.0) * 0.12 + 2.0;
        std::printf("  Search %-24s -> %4u matches | sim: %5.2f ms | SD: %2u reads (%6u B) | ESP32-S3 est: %5.1f ms\n",
                    q, (unsigned)r.total_matches, avg_ms, (unsigned)r.sd_reads, (unsigned)r.sd_bytes, est_esp_ms);
        CHECK(r.total_matches >= min_expected, q);
        return r;
    };

    std::printf("[BENCH] Search Engine Benchmarks:\n");
    auto r1 = bench("faith hope charity", SearchFilter::All, 0, 1);
    CHECK(r1.book_counts[45] >= 1, "1 Corinthians must match 'faith hope charity'");
    auto r2 = bench("\"for god so loved\"", SearchFilter::All, 0, 1);
    CHECK(r2.total_matches == 1 && r2.hits[0].book_idx == 42 && r2.hits[0].chapter == 3 && r2.hits[0].verse == 16,
          "Phrase 'for god so loved' must match John 3:16");
    bench("\"in the beginning\"", SearchFilter::All, 0, 3);
    auto r_ot = bench("shepherd", SearchFilter::OldTestament, 0, 25);
    auto r_nt = bench("shepherd", SearchFilter::NewTestament, 0, 10);
    CHECK(r_ot.total_matches > r_nt.total_matches, "OT should have more 'shepherd' matches than NT");
    auto r_bk = bench("shepherd", SearchFilter::CurrentBook, 18, 2); // Psalms
    CHECK(r_bk.total_matches >= 2 && r_bk.book_counts[18] == r_bk.total_matches, "Book filter must restrict to Psalms");
    auto r_none = bench("xyzzynotaword", SearchFilter::All, 0, 0);
    CHECK(r_none.total_matches == 0, "Nonexistent word must return 0 matches");

    // =========================================================================
    // 4. Graceful Missing SD Card Test
    // =========================================================================
    {
        SimHAL no_sd(sd_root, false);
        BibleApp app_nosd(no_sd);
        CHECK(!app_nosd.init(), "init() should return false when SD missing");
        no_sd.advanceMs(1500);
        app_nosd.tick();
        CHECK(app_nosd.currentScreen() == Screen::MissingSD, "Must transition to MissingSD screen gracefully");
        // Now insert SD and tap Retry
        no_sd.setSDPresent(true);
        app_nosd.tap(160, 400);
        CHECK(app_nosd.currentScreen() == Screen::Home, "Must recover to Home once SD card inserted");
        std::printf("[PASS] Missing SD card graceful handling & hot-recovery\n");
    }

    // =========================================================================
    // Jump positioning across font sizes and orientations
    // =========================================================================
    {
        SimHAL jh(sd_root, true);
        BibleApp app(jh);
        CHECK(app.init(), "Jump test app init");
        jh.advanceMs(1500);
        app.tick();

        auto compact = [](const std::string& in) {
            std::string out;
            for (unsigned char c : in) if (c > 0x20) out.push_back((char)c);
            return out;
        };

        std::mt19937 rng(316);
        std::vector<BibleRef> refs;
        auto addVid = [&](uint32_t vid) {
            VerseMeta vm;
            CHECK(app.bible().loadVerseMeta(jh, vid, vm), "load verse metadata");
            refs.push_back(BibleRef(vm.book_idx, vm.chapter_num, vm.verse_num));
        };
        for (int i = 0; i < 60; ++i) addVid(rng() % app.bible().verseCount());
        const size_t random_count = refs.size();

        refs.push_back(BibleRef(42, 3, 16)); // John 3:16
        refs.push_back(BibleRef(0, 1, 1));   // Beginning of the Bible
        refs.push_back(BibleRef(65, 22, 21));// End of the Bible
        refs.push_back(BibleRef(18, 119, 176));
        refs.push_back(BibleRef(16, 8, 9));  // Esther 8:9, longest KJV verse
        refs.push_back(BibleRef(64, 1, 25));
        for (int i = 0; i < 10; ++i) {
            const auto& ci = app.bible().chapterByGlobalIdx((uint16_t)(rng() % app.bible().chapterCount()));
            refs.push_back(BibleRef(ci.book_idx, ci.chapter_num, (uint8_t)ci.verse_count));
        }

        int before = g_failures;
        int checked = 0, full = 0, oversized = 0, ends = 0;
        for (int orient = 0; orient < 2; ++orient) {
            app.setLandscape(orient == 1);
            for (int size = 0; size < 4; ++size) {
                app.setFontSize((uint8_t)size);
                for (size_t ri = 0; ri < refs.size(); ++ri) {
                    const BibleRef& ref = refs[ri];
                    app.jumpTo(ref, true, true);
                    const auto& pages = app.readerPages();
                    int pi = app.readerPageIndex();
                    CHECK(pi >= 0 && pi < (int)pages.size(), "jump page index valid");
                    if (pi < 0 || pi >= (int)pages.size()) continue;
                    const ReaderPage& pg = pages[pi];

                    Verse v;
                    CHECK(app.bible().loadVerseById(jh, app.bible().refToVerseId(ref), v), "load target verse");
                    std::string expected = compact(BibleData::stripMarkup(v.text));
                    std::string visible;
                    int verse_h = 0;
                    for (const auto& p2 : pages)
                        for (const auto& ln : p2.lines)
                            if (!ln.is_heading && ln.verse_num == ref.verse) verse_h += ln.h;

                    bool reached = false, ok = app.highlightedTarget() == ref.verse;
                    int context = 0;
                    const int bottom = jh.height() - 58;
                    for (const auto& ln : pg.lines) {
                        if (ln.y < 60 || ln.y + ln.h > bottom) ok = false;
                        if (!ln.is_heading && ln.verse_num == ref.verse) {
                            reached = true;
                            for (const auto& sp : ln.spans)
                                if (!sp.superscript) visible += compact(sp.text);
                        } else if (!reached) {
                            if (ln.is_heading) {
                                if (ref.verse != 1) ok = false;
                            } else {
                                ++context;
                                if (ln.verse_num + 1 != ref.verse) ok = false;
                            }
                        }
                    }
                    if (!reached || context > 2) ok = false;

                    bool fits = verse_h <= bottom - 60;
                    if (fits) {
                        ++full;
                        if (visible != expected) ok = false;
                    } else {
                        ++oversized;
                        if (visible.empty() || expected.compare(0, visible.size(), visible) != 0) ok = false;
                        if (pg.lines.empty() || pg.lines.front().verse_num != ref.verse) ok = false;
                    }

                    const auto& ci = app.bible().chapterInfo(ref.book, ref.chapter);
                    if (ref.verse == ci.verse_count) {
                        ++ends;
                        if (fits && pi != (int)pages.size() - 1) ok = false;
                    }

                    // Re-pagination must preserve every line and every verse in order.
                    std::string all_text, chapter_text;
                    for (const auto& p2 : pages) {
                        if (p2.lines.empty()) ok = false;
                        for (const auto& ln : p2.lines) {
                            if (ln.y < 60 || ln.y + ln.h > bottom) ok = false;
                            if (!ln.is_heading)
                                for (const auto& sp : ln.spans)
                                    if (!sp.superscript) all_text += compact(sp.text);
                        }
                    }
                    if (!ok || ri % 10 == 0) {
                        for (int k = 1; k <= ci.verse_count; ++k) {
                            Verse cv;
                            app.bible().loadVerseById(jh, app.bible().refToVerseId(BibleRef(ref.book, ref.chapter, (uint8_t)k)), cv);
                            chapter_text += compact(BibleData::stripMarkup(cv.text));
                        }
                        if (all_text != chapter_text) ok = false;
                    }

                    if (!ok) {
                        std::fprintf(stderr, "JUMP FAIL %s orientation=%d size=%d page=%d/%zu context=%d verse_h=%d\n",
                                     app.bible().formatRef(ref, true).c_str(), orient, size, pi + 1, pages.size(), context, verse_h);
                        ++g_failures;
                    }

                    // Changing font size and orientation must retain the highlighted target.
                    if (ri % 8 == 0) {
                        app.setFontSize((uint8_t)((size + 1) % 4));
                        app.setLandscape(orient == 0);
                        const auto& changed = app.readerPages();
                        int cp = app.readerPageIndex();
                        bool found_start = false;
                        if (cp >= 0 && cp < (int)changed.size()) {
                            int before_target = 0;
                            for (const auto& ln : changed[cp].lines) {
                                if (!ln.is_heading && ln.verse_num == ref.verse) {
                                    for (const auto& sp : ln.spans)
                                        if (sp.superscript) found_start = true;
                                    break;
                                }
                                if (!ln.is_heading) ++before_target;
                            }
                            if (before_target > 2) found_start = false;
                        }
                        CHECK(found_start, "target retained after font/orientation change");
                        app.setLandscape(orient == 1);
                        app.setFontSize((uint8_t)size);
                    }
                    ++checked;
                }
            }
        }
        // Exercise paging across the focused boundary: forward then back must restore the same page.
        app.setLandscape(false);
        app.setFontSize(2);
        app.jumpTo(BibleRef(42, 3, 16), true, true);
        int original = app.readerPageIndex();
        CHECK(original > 0 && original + 1 < (int)app.readerPages().size(), "John 3:16 has neighboring pages");
        app.swipe(280, 250, 40, 250);
        CHECK(app.readerPageIndex() == original + 1, "swipe forward from focused page");
        app.swipe(40, 250, 280, 250);
        CHECK(app.readerPageIndex() == original, "swipe back to focused page");
        app.swipe(40, 250, 280, 250);
        CHECK(app.readerPageIndex() == original - 1, "swipe to page before focused page");

        std::printf("[%s] Jump positioning: %zu random + %zu boundary references, 4 sizes, 2 orientations = %d jumps (%d fully visible, %d longer than one screen, %d chapter endings)\n",
                    g_failures == before ? "PASS" : "FAIL", random_count, refs.size() - random_count,
                    checked, full, oversized, ends);
    }

    // =========================================================================
    // 5. 10,000-Step Monkey & Touch Fuzz Test (under ASan + UBSan!)
    // =========================================================================
    {
        SimHAL fuzz_hal(sd_root, true);
        BibleApp app(fuzz_hal);
        app.init();
        fuzz_hal.advanceMs(1500);
        app.tick();

        std::mt19937 rng(20261230);
        for (int step = 0; step < 10000; ++step) {
            int W = fuzz_hal.width(), H = fuzz_hal.height();
            int action = rng() % 20;
            if (action < 15) {
                // Random tap
                int x = rng() % W;
                int y = rng() % H;
                app.handleTouch(true, x, y);
                app.handleTouch(false, x, y);
                fuzz_hal.advanceMs(150);
                app.tick();
            } else if (action < 18) {
                // Random swipe
                int y = 80 + (rng() % (H - 160));
                if (rng() % 2) app.swipe(W - 30, y, 30, y);
                else app.swipe(30, y, W - 30, y);
            } else if (action == 18) {
                // Advance time (tests auto-dim & sleep wake)
                fuzz_hal.advanceMs(rng() % 200000);
                app.tick();
            } else {
                // Random screen jump
                app.openScreen((Screen)(2 + (rng() % 10)));
            }
            if ((step % 50) == 0) app.render();
        }
        std::printf("[PASS] 10,000-step monkey & touch fuzz test completed with 0 crashes\n");
    }
    // The fuzzy run can change and save settings; later tests expect defaults.
    std::filesystem::remove(sd_root + "/kjv/user_state.dat");


    // SD layouts: root files, mounted card with missing files, invalid file, absent card
    {
        namespace fs = std::filesystem;
        fs::create_directories(g_test_tmp + "/kjv_sd_root");
        fs::create_directories(g_test_tmp + "/kjv_sd_empty");
        fs::create_directories(g_test_tmp + "/kjv_sd_bad/kjv");
        for (const char* n : {"kjv.bin", "kjv.idx"})
            fs::copy_file(fs::path(sd_root) / "kjv" / n, fs::path(g_test_tmp) / "kjv_sd_root" / n, fs::copy_options::overwrite_existing);
        { std::ofstream f(g_test_tmp + "/kjv_sd_bad/kjv/kjv.bin", std::ios::binary); f << "NOTKJV"; }

        SimHAL root((g_test_tmp + "/kjv_sd_root"), true);
        BibleApp app_root(root);
        CHECK(app_root.init(), "root-level kjv.bin/kjv.idx should load");
        root.advanceMs(1500);
        app_root.tick();
        CHECK(app_root.currentScreen() == Screen::Home, "root layout should reach Home");

        SimHAL empty((g_test_tmp + "/kjv_sd_empty"), true);
        BibleApp app_empty(empty);
        CHECK(!app_empty.init(), "mounted card without kjv files should not load");
        empty.advanceMs(1500);
        app_empty.tick();
        CHECK(app_empty.currentScreen() == Screen::MissingSD, "missing kjv files should show message screen");
        app_empty.tap(160, 400);
        CHECK(app_empty.currentScreen() == Screen::MissingSD, "retry without files stays on message screen");

        SimHAL bad((g_test_tmp + "/kjv_sd_bad"), true);
        BibleApp app_bad(bad);
        CHECK(!app_bad.init(), "invalid kjv.bin should not load");
        bad.advanceMs(1500);
        app_bad.tick();
        CHECK(app_bad.currentScreen() == Screen::MissingSD, "invalid kjv.bin should show message screen");

        SimHAL absent(sd_root, false);
        BibleApp app_abs(absent);
        CHECK(!app_abs.init(), "absent card should not load");
        absent.advanceMs(1500);
        app_abs.tick();
        CHECK(app_abs.currentScreen() == Screen::MissingSD, "absent card should show insert screen");
        // simulated hanging/failing mount: repeated retries must return promptly
        for (int i = 0; i < 5; ++i) {
            absent.advanceMs(2500);
            app_abs.tick();
        }
        CHECK(app_abs.currentScreen() == Screen::MissingSD, "failed mount retries must not leave the message screen");
        std::printf("[PASS] SD root layout, missing files, invalid files, and absent/failing mount\n");
    }

    {
        std::filesystem::create_directories(g_test_tmp + "/kjv_sd_runtime");
        for (const char* n : {"kjv.bin", "kjv.idx"})
            std::filesystem::copy_file(std::filesystem::path(sd_root) / "kjv" / n,
                                       std::filesystem::path(g_test_tmp) / "kjv_sd_runtime" / n,
                                       std::filesystem::copy_options::overwrite_existing);
        struct FsHAL : SimHAL {
            bool exfat = true;
            FsHAL() : SimHAL(g_test_tmp + "/kjv_sd_runtime", true) {}
            bool sdReady() const override { return !exfat && SimHAL::sdReady(); }
            bool mountSD() override { return sdReady(); }
            const char* sdFilesystem() const override { return !SimHAL::sdReady() ? "unknown" : exfat ? "exFAT" : "FAT32"; }
            const char* sdCardType() const override { return SimHAL::sdReady() ? "SDXC" : "none"; }
        };
        FsHAL h;
        BibleApp a(h);
        CHECK(!a.init(), "exFAT card must not load Bible");
        h.advanceMs(1500);
        a.tick();
        CHECK(a.currentScreen() == Screen::MissingSD, "exFAT shows message");
        CHECK(a.readerPages().empty(), "no fallback text for exFAT");
        h.exfat = false;
        h.advanceMs(2500);
        a.tick();
        CHECK(a.currentScreen() == Screen::Home, "FAT32 replacement recovers");
        a.jumpTo({18, 23, 1});
        CHECK(!a.readerPages().empty(), "root-level Bible chapter can be read");
        h.setSDPresent(false);
        a.tick();
        CHECK(a.currentScreen() == Screen::MissingSD, "removing card while reading shows message");
        CHECK(!a.bible().isLoaded() && a.readerPages().empty(), "removed card clears displayed text");
        h.setLandscape(true);
        a.render();
        h.setSDPresent(true);
        h.advanceMs(2500);
        a.tick();
        CHECK(a.currentScreen() == Screen::Home && a.bible().isLoaded(), "reinserted card recovers");
        std::printf("[PASS] exFAT message, root-level reading, runtime card removal and recovery\n");
    }

    // =========================================================================
    // Simulated SD firmware updates
    // =========================================================================
    {
        using namespace updatetest;
        using fwupdate::Result;
        const std::string root = (g_test_tmp + "/kjv_sd_update");
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root);

        fwupdate::Sha256 sha;
        sha.update("abc", 3);
        uint8_t digest[32];
        sha.finish(digest);
        char hex[65] = {0};
        for (int i = 0; i < 32; ++i) std::snprintf(hex+i*2, 3, "%02x", digest[i]);
        CHECK(std::strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0,
              "SHA-256 abc test vector");

        Bytes app = synthetic();
        Bytes good = package(app);

        {
            SimHAL hal(sd_root, false);
            SimUpdateHost host(root);
            CHECK(fwupdate::run(hal, host).result == Result::None, "No SD means no update");
            SimHAL empty(root, true);
            CHECK(fwupdate::run(empty, host).result == Result::None, "No update file means no update");
        }

        auto rejected = [&](const char* name, const Bytes& data) {
            writeFile(root + fwupdate::kUpdatePath, data);
            SimHAL hal(root, true);
            SimUpdateHost host(root);
            auto out = fwupdate::run(hal, host);
            bool ok = out.result == Result::Rejected && host.begins == 0 &&
                      host.active == Bytes({'o','l','d'}) && !out.message.empty() &&
                      std::filesystem::exists(root + fwupdate::kRejectedPath) &&
                      !std::filesystem::exists(root + fwupdate::kUpdatePath);
            CHECK(ok, name);
        };
        rejected("Garbage update rejected before flashing", Bytes(1000, 0x42));
        rejected("Raw app without update trailer rejected", app);
        Bytes corrupt = good;
        corrupt[500] ^= 0x01;
        rejected("Corrupted update rejected", corrupt);
        Bytes truncated(good.begin(), good.end()-10);
        rejected("Truncated update rejected", truncated);
        rejected("Wrong trailer board rejected", package(app, "OTHER-BOARD"));
        rejected("Wrong embedded board rejected", package(synthetic("KJVBOARD:OTHER-BOARD")));
        Bytes chip = app;
        chip[12] = 0;
        rejected("Wrong chip rejected", package(chip));

        {
            writeFile(root + fwupdate::kDonePath, Bytes{'p','r','e','v'});
            writeFile(root + fwupdate::kUpdatePath, good);
            SimHAL hal(root, true);
            SimUpdateHost host(root);
            auto out = fwupdate::run(hal, host);
            CHECK(out.result == Result::Installed, "Good update installed");
            CHECK(host.active == app, "Good update flashes application without trailer");
            CHECK(host.lastPercent == 100, "Update progress reaches 100");
            CHECK(readFile(root + fwupdate::kDonePath) == good, "Update renamed to kjv-update.done");
            CHECK(!std::filesystem::exists(root + fwupdate::kUpdatePath), "Update removed from pending path");
            CHECK(fwupdate::run(hal, host).result == Result::None, "Completed update does not repeat");
        }

        for (int failure = 0; failure < 5; ++failure) {
            writeFile(root + fwupdate::kUpdatePath, good);
            SimHAL hal(root, true);
            SimUpdateHost host(root);
            host.failWrite = failure == 0;
            host.failFinish = failure == 1;
            host.failRename = failure == 2;
            host.failActivate = failure == 3;
            host.corruptFlash = failure == 4;
            auto out = fwupdate::run(hal, host);
            CHECK(out.result == Result::Failed && host.active == Bytes({'o','l','d'}),
                  "Failed update keeps old firmware");
        }

        const std::string actual = g_project_root + "/kjv-update.bin";
        if (std::filesystem::exists(actual)) {
            Bytes real = readFile(actual);
            writeFile(root + fwupdate::kUpdatePath, real);
            SimHAL hal(root, true);
            SimUpdateHost host(root);
            auto out = fwupdate::run(hal, host);
            CHECK(out.result == Result::Installed &&
                  host.active == Bytes(real.begin(), real.end() - 96),
                  "Released kjv-update.bin installs in simulation");
        }
        std::filesystem::remove_all(root);
        std::printf("[PASS] Simulated SD update: good, bad, wrong-board, and failed-write cases\n");
    }

    // About & Licenses navigation in both orientations
    {
        SimHAL hal(sd_root, true);
        BibleApp app(hal);
        CHECK(app.init(), "About test init");
        for (int i = 0; i < 100; ++i) app.user().toggleBookmark(BibleRef{42, 1, (uint8_t)(i % 50 + 1)});
        for (int land = 0; land < 2; ++land) {
            app.setLandscape(land != 0);
            app.openScreen(Screen::Settings);
            app.render();
            int H = hal.height();
            app.tap(60, H - 32);
            CHECK(app.currentScreen() == Screen::About, "Settings opens About & Licenses");
            int W = hal.width();
            auto first = updatetest::Bytes(reinterpret_cast<uint8_t*>(hal.framebuffer()),
                               reinterpret_cast<uint8_t*>(hal.framebuffer()) + W*H*2);
            app.tap(W - 68, H - 36);
            auto second = updatetest::Bytes(reinterpret_cast<uint8_t*>(hal.framebuffer()),
                                reinterpret_cast<uint8_t*>(hal.framebuffer()) + W*H*2);
            CHECK(first != second, "About Down scrolls");
            app.swipe(W/2, 220, W/2, 120);
            app.swipe(W/2, 120, W/2, 220);
            app.swipe(W/2, 120, W/2, 220);
            app.tap(30, 27);
            CHECK(app.currentScreen() == Screen::Settings, "About Back returns to Settings");
        }
        std::printf("[PASS] About & Licenses navigation and scrolling\n");
    }

    touchHardwareTests(sd_root);
    planSafetyTests();
    release116Tests();
    screenPower118Tests(sd_root);
    touchWrites118Tests(sd_root);
    hold119Tests(sd_root);
    tapLatency119Tests(sd_root);
    delayedBounce119Tests(sd_root);
    powerOff1110Tests(sd_root);

    if (g_failures > 0) {
        std::fprintf(stderr, "TOTAL FAILURES: %d\n", g_failures);
        return 1;
    }
    std::printf("ALL AUTOMATED TESTS PASSED (ASan + UBSan clean)!\n");
    return 0;
}
