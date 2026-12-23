#include "capture/window_locator.hpp"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace ls {

namespace {

struct Box {
    int x0, y0, x1, y1; // x1 and y1 exclusive; empty if x1 <= x0
};

// Everything around the window, its shadow included, is pure black
Box contentBox(const CapturedFrame& f) {
    const int w = static_cast<int>(f.width), h = static_cast<int>(f.height);
    Box b{w, h, 0, 0};
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = f.rgba.data() + static_cast<size_t>(y) * w * 4;
        auto lit = [&](int x) { return (row[x * 4] | row[x * 4 + 1] | row[x * 4 + 2]) != 0; };
        int l = 0;
        while (l < w && !lit(l)) ++l;
        if (l == w) continue;
        int r = w;
        while (!lit(r - 1)) --r;
        b.x0 = std::min(b.x0, l);
        b.x1 = std::max(b.x1, r);
        b.y0 = std::min(b.y0, y);
        b.y1 = y + 1;
    }
    return b;
}

// Green is at the same place in RGBA and BGRA
std::vector<uint8_t> greenOf(const CapturedFrame& f) {
    std::vector<uint8_t> g(static_cast<size_t>(f.width) * f.height);
    for (size_t i = 0; i < g.size(); ++i) g[i] = f.rgba[i * 4 + 1];
    return g;
}

struct Point {
    int x, y;
    uint8_t v, right, below;
};

// Written so that the compiler vectorizes it (byte arithmetic only, no aliasing); it runs over a billion pixels
void countMatches(const uint8_t* __restrict s, int stride, const Point& p, uint8_t* __restrict out, int count) {
    const uint8_t* __restrict below = s + stride;
    const uint8_t v = static_cast<uint8_t>(p.v - 6), r = static_cast<uint8_t>(p.right - 6), b = static_cast<uint8_t>(p.below - 6);
    for (int i = 0; i < count; ++i) {
        const uint8_t d0 = static_cast<uint8_t>(s[i] - v), d1 = static_cast<uint8_t>(s[i + 1] - r), d2 = static_cast<uint8_t>(below[i] - b);
        const uint8_t worst = std::max(std::max(d0, d1), d2); // each is 0..12 when within 6 of the point
        out[i] = static_cast<uint8_t>(out[i] + (worst <= 12 ? 1 : 0));
    }
}

} // namespace

bool isSmallWindow(const CapturedFrame& f) {
    const Box b = contentBox(f);
    return b.x1 > b.x0 && (b.x1 < static_cast<int>(f.width) * 9 / 10 || b.y1 < static_cast<int>(f.height) * 9 / 10);
}

std::optional<LocatedWindow> locateWindow(const CapturedFrame& window, const CapturedFrame& screen) {
    const int w = static_cast<int>(window.width), h = static_cast<int>(window.height);
    if (window.width != screen.width || window.height != screen.height) return std::nullopt;
    const Box b = contentBox(window);
    if (b.x1 - b.x0 < 16 || b.y1 - b.y0 < 16) return std::nullopt;
    const std::vector<uint8_t> win = greenOf(window), scr = greenOf(screen);

    // The sharpest corner of each grid cell: a straight line would match all along itself. Spread out, so a moving picture still leaves the still parts to go by.
    std::vector<Point> points;
    constexpr int kCols = 20, kRows = 12; // at most 240 points: the counters below are bytes
    for (int c = 0; c < kCols * kRows; ++c) {
        const int cx = c % kCols, cy = c / kCols;
        const int x0 = b.x0 + (b.x1 - b.x0 - 1) * cx / kCols, x1 = b.x0 + (b.x1 - b.x0 - 1) * (cx + 1) / kCols;
        const int y0 = b.y0 + (b.y1 - b.y0 - 1) * cy / kRows, y1 = b.y0 + (b.y1 - b.y0 - 1) * (cy + 1) / kRows;
        int best = 24;
        Point p{};
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const uint8_t* s = &win[static_cast<size_t>(y) * w + x];
                const int across = std::abs(s[0] - s[1]), down = std::abs(s[0] - s[w]);
                const int detail = across + down + 4 * std::min(across, down);
                if (detail > best) {
                    best = detail;
                    p = {x, y, s[0], s[1], s[w]};
                }
            }
        }
        if (best > 24) points.push_back(p);
    }
    if (points.size() < 8) return std::nullopt;

    // For every possible position of the window: how many of the points look the same on the screen
    const int minDx = -(b.x0 + b.x1) / 2, maxDx = w + minDx; // at least half of the window is on the monitor
    const int minDy = -(b.y0 + b.y1) / 2, maxDy = h + minDy;
    std::vector<uint8_t> hits(static_cast<size_t>(maxDx - minDx));
    constexpr int kLead = 4; // more points than any other position, or it may be the wrong one
    int best = 0, bestX = 0, bestY = 0, second = 0;
    auto offer = [&](int count, int dx, int dy) {
        const bool near = std::abs(dx - bestX) <= 2 && std::abs(dy - bestY) <= 2;
        if (count > best) {
            if (!near) second = best;
            best = count;
            bestX = dx;
            bestY = dy;
        } else if (!near) {
            second = std::max(second, count);
        }
    };
    for (int dy = minDy; dy < maxDy; ++dy) {
        std::fill(hits.begin(), hits.end(), 0);
        for (const Point& p : points) {
            const int y = p.y + dy;
            if (y < 0 || y >= h - 1) continue;
            const int from = std::max(minDx, -p.x), to = std::min(maxDx, w - 1 - p.x);
            countMatches(scr.data() + static_cast<size_t>(y) * w + p.x + from, w, p, hits.data() + (from - minDx), to - from);
        }
        const uint8_t rowMax = *std::max_element(hits.begin(), hits.end());
        if (rowMax + kLead <= best) continue;
        for (size_t i = 0; i < hits.size(); ++i) {
            if (hits[i] + kLead > best) offer(hits[i], minDx + static_cast<int>(i), dy);
        }
    }
    const int n = static_cast<int>(points.size());
    if (best < std::max(6, n / 10) || second + kLead > best) return std::nullopt; // not there, or ambiguous

    LocatedWindow r{bestX, bestY, b.x0 + bestX, b.y0 + bestY, b.x1 - b.x0, b.y1 - b.y0, static_cast<float>(best) / n};
    // Only black around it on the screen too: a fullscreen game with black bars
    size_t lit = 0;
    for (int y = 0; y < h; y += 4) {
        for (int x = 0; x < w; x += 4) {
            if ((x < r.x || x >= r.x + r.width || y < r.y || y >= r.y + r.height) &&
                scr[static_cast<size_t>(y) * w + x] > 0) ++lit;
        }
    }
    if (bestX == 0 && bestY == 0 && lit * 16 * 200 < static_cast<size_t>(w) * h) r = {0, 0, 0, 0, w, h, r.match};
    return r;
}

} // namespace ls
