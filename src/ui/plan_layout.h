#pragma once
#include <algorithm>
#include <cstddef>

// Geometry of the reading plan screen, shared by rendering, hit handling and tests.
// Every rectangle the plan screen draws as a control is listed here, so a test can
// check that none of them overlap in portrait (320x480) or landscape (480x320).
struct PlanBox {
    int x = 0, y = 0, w = 0, h = 0;
    int right() const { return x + w; }
    int bottom() const { return y + h; }
    bool overlaps(const PlanBox& o) const {
        return w > 0 && h > 0 && o.w > 0 && o.h > 0 &&
               x < o.right() && o.x < right() && y < o.bottom() && o.y < bottom();
    }
    bool inside(int W, int H) const { return x >= 0 && y >= 0 && right() <= W && bottom() <= H; }
};

struct PlanLayout {
    int cols = 1;        // chapter buttons per row (2 in landscape)
    int rows = 1;        // chapter button rows per page
    int per_page = 1;    // cols * rows
    int row_h = 54;
    int row_step = 60;
    int top = 164;       // first chapter row
    bool pager = false;  // show chapter pager row
    PlanBox prev_day, next_day;   // day selector
    PlanBox progress_text, progress_bar;
    PlanBox pager_prev, pager_next, pager_label;
    PlanBox done;                 // Mark Day Complete
    PlanBox chapter[16];          // slots on one page (per_page <= 16)
};

inline PlanLayout planLayout(int W, int H, size_t chapters) {
    PlanLayout L;
    const bool land = W > H;
    const int pad = 12;
    const int done_h = land ? 46 : 56;
    const int done_top = H - (land ? 52 : 66);
    L.done = {pad, done_top, W - pad * 2, done_h};

    const int day_y = land ? 58 : 62;
    const int day_h = land ? 44 : 50;
    L.prev_day = {pad, day_y, 62, day_h};
    L.next_day = {W - pad - 62, day_y, 62, day_h};
    if (land) {
        L.progress_text = {pad, 104, W - pad * 2, 23};
        L.progress_bar = {pad, 129, W - pad * 2, 6};
        L.top = 141;
        L.row_h = 46;
        L.row_step = 50;
        L.cols = 2;
    } else {
        L.progress_text = {pad, 120, W - pad * 2, 18};
        L.progress_bar = {pad, 142, W - pad * 2, 10};
        L.top = 164;
        L.row_h = 54;
        L.row_step = 60;
        L.cols = 1;
    }

    const int pager_h = 44;
    int gap = 6;
    auto fit_rows = [&](int bottom_limit) {
        int avail = bottom_limit - gap - L.top;
        return std::max(1, (avail + (L.row_step - L.row_h)) / L.row_step);
    };
    int rows_fit = fit_rows(done_top);
    if ((int)chapters > rows_fit * L.cols) {
        L.pager = true;
        const int done_top_now = L.done.y;
        if (land) {
            // In landscape the pager shares the bottom row with Mark Day Complete,
            // keeping two rows of chapters and the normal header spacing.
            rows_fit = fit_rows(done_top_now);
        } else {
            rows_fit = fit_rows(done_top_now - gap - pager_h);
        }
    }
    L.rows = rows_fit;
    L.per_page = std::min(16, L.rows * L.cols);

    const int col_gap = 8;
    const int col_w = (W - pad * 2 - col_gap * (L.cols - 1)) / L.cols;
    for (int i = 0; i < L.per_page; ++i) {
        int r = i / L.cols, c = i % L.cols;
        L.chapter[i] = {pad + c * (col_w + col_gap), L.top + r * L.row_step, col_w, L.row_h};
    }
    if (L.pager) {
        if (land) {
            int py = L.done.y + (L.done.h - pager_h) / 2;
            L.pager_prev = {pad, py, 78, pager_h};
            L.pager_label = {pad + 80, py, 48, pager_h};
            L.pager_next = {pad + 130, py, 78, pager_h};
            int dx = pad + 130 + 78 + 8;
            L.done = {dx, L.done.y, W - pad - dx, L.done.h};
        } else {
            int py = L.done.y - gap - pager_h;
            L.pager_prev = {pad, py, 90, pager_h};
            L.pager_next = {W - pad - 90, py, 90, pager_h};
            L.pager_label = {pad + 94, py, W - 2 * (pad + 94), pager_h};
        }
    }
    return L;
}
