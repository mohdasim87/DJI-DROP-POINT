// sight/draw.cpp
#include "draw.h"

#include <algorithm>
#include <cmath>

#include "font8x8.h"

namespace droppoint::sight {

namespace {

// Writes luma for one pixel and, when the pixel sits at the top-left of its
// 2x2 block (or the block is now fully decided), chroma for that block.
// I420 chroma is per 2x2 cell: we write u/v at (x/2, y/2) for any covered
// pixel — last write wins within a block, which is fine since a glyph or
// shape paints one colour at a time.
void PutPixel(Frame& f, int x, int y, const Color& c) {
    if (x < 0 || y < 0 || x >= f.width || y >= f.height) return;
    f.y[static_cast<std::size_t>(y) * f.width + x] = c.y;
    const int cw = f.width / 2;
    const std::size_t ci = static_cast<std::size_t>(y / 2) * cw + x / 2;
    if (ci < f.u.size()) {
        f.u[ci] = c.u;
        f.v[ci] = c.v;
    }
}

}  // namespace

void Fill(Frame& f, const Color& c) {
    std::fill(f.y.begin(), f.y.end(), c.y);
    std::fill(f.u.begin(), f.u.end(), c.u);
    std::fill(f.v.begin(), f.v.end(), c.v);
}

void FillRect(Frame& f, int x, int y, int w, int h, const Color& c) {
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(f.width, x + w);
    const int y1 = std::min(f.height, y + h);
    for (int yy = y0; yy < y1; ++yy) {
        for (int xx = x0; xx < x1; ++xx) {
            f.y[static_cast<std::size_t>(yy) * f.width + xx] = c.y;
        }
    }
    // Chroma: cover the 2x2 blocks the rect touches.
    const int cw = f.width / 2;
    for (int yy = y0 / 2; yy <= (y1 - 1) / 2 && yy * 2 < f.height; ++yy) {
        if (yy < 0) continue;
        for (int xx = x0 / 2; xx <= (x1 - 1) / 2 && xx * 2 < f.width; ++xx) {
            if (xx < 0) continue;
            const std::size_t ci = static_cast<std::size_t>(yy) * cw + xx;
            f.u[ci] = c.u;
            f.v[ci] = c.v;
        }
    }
}

void Line(Frame& f, int x0, int y0, int x1, int y1, int thickness, const Color& c) {
    // DDA plus a thickness brush (a filled square centred on each step).
    const int dx = x1 - x0;
    const int dy = y1 - y0;
    const int steps = std::max(std::abs(dx), std::abs(dy));
    const int half = std::max(0, thickness / 2);
    if (steps == 0) {
        FillRect(f, x0 - half, y0 - half, 2 * half + 1, 2 * half + 1, c);
        return;
    }
    for (int i = 0; i <= steps; ++i) {
        const int px = x0 + dx * i / steps;
        const int py = y0 + dy * i / steps;
        FillRect(f, px - half, py - half, 2 * half + 1, 2 * half + 1, c);
    }
}

void Circle(Frame& f, int cx, int cy, int r, int thickness, const Color& c) {
    // Angle-stepped outline; step small enough that consecutive points touch.
    const int steps = std::max(16, r * 8);
    const int half = std::max(0, thickness / 2);
    for (int i = 0; i < steps; ++i) {
        const double a = 2.0 * 3.14159265358979323846 * i / steps;
        const int px = cx + static_cast<int>(std::lround(r * std::cos(a)));
        const int py = cy + static_cast<int>(std::lround(r * std::sin(a)));
        FillRect(f, px - half, py - half, 2 * half + 1, 2 * half + 1, c);
    }
}

void FilledCircle(Frame& f, int cx, int cy, int r, const Color& c) {
    for (int yy = cy - r; yy <= cy + r; ++yy) {
        const int dy = yy - cy;
        const int half_w = static_cast<int>(std::sqrt(static_cast<double>(r * r - dy * dy)) + 0.5);
        for (int xx = cx - half_w; xx <= cx + half_w; ++xx) {
            PutPixel(f, xx, yy, c);
        }
    }
}

void FilledTriangle(Frame& f, int x0, int y0, int x1, int y1, int x2, int y2, const Color& c) {
    // Barycentric fill over the bounding box.
    const int min_x = std::max(0, std::min({x0, x1, x2}));
    const int max_x = std::min(f.width - 1, std::max({x0, x1, x2}));
    const int min_y = std::max(0, std::min({y0, y1, y2}));
    const int max_y = std::min(f.height - 1, std::max({y0, y1, y2}));
    const double denom = static_cast<double>((y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2));
    if (std::fabs(denom) < 1e-9) return;
    for (int yy = min_y; yy <= max_y; ++yy) {
        for (int xx = min_x; xx <= max_x; ++xx) {
            const double w0 = ((y1 - y2) * (xx - x2) + (x2 - x1) * (yy - y2)) / denom;
            const double w1 = ((y2 - y0) * (xx - x2) + (x0 - x2) * (yy - y2)) / denom;
            const double w2 = 1.0 - w0 - w1;
            if (w0 >= -0.001 && w1 >= -0.001 && w2 >= -0.001) PutPixel(f, xx, yy, c);
        }
    }
}

int TextWidth(int scale, const std::string& s) {
    return static_cast<int>(s.size()) * kGlyphPx * std::max(1, scale);
}

void Text(Frame& f, int x, int y, int scale, const std::string& s, const Color& c) {
    const int sc = std::max(1, scale);
    for (std::size_t i = 0; i < s.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(s[i]);
        const int gx = x + static_cast<int>(i) * kGlyphPx * sc;
        if (gx >= f.width) break;
        if (gx + kGlyphPx * sc <= 0) continue;
        if (ch < 0x20 || ch > 0x7E) continue;  // renders as a blank cell
        const std::uint8_t* glyph = kFont8x8[ch - 0x20];
        for (int row = 0; row < kGlyphPx; ++row) {
            const std::uint8_t bits = glyph[row];
            for (int col = 0; col < kGlyphPx; ++col) {
                if (bits & (1u << col)) {
                    FillRect(f, gx + col * sc, y + row * sc, sc, sc, c);
                }
            }
        }
    }
}

}  // namespace droppoint::sight
