// sight/sight_renderer.cpp
//
// Layout (1280x720): a 64 px full-width banner on top, a 28 px amber
// caution band below it (space is always reserved for it so the map does
// not jump when a caution appears), a data panel on the left (x < ~440)
// with one value per row and a wind inset at the bottom, and a square
// heading-up map right of centre fitted below the bands (cx ~800,
// cy ~406, radius <= 300 px). The aircraft is fixed at the map centre,
// nose up; the world rotates.
#include "sight_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "draw.h"

namespace droppoint::sight {

namespace {

constexpr double kPi = 3.14159265358979323846;
const std::vector<double>& RangeSteps() {
    static const std::vector<double> steps{10, 20, 50, 100, 200, 500, 1000, 2000};
    return steps;
}

const Color kBg       = FromRgb(12, 14, 18);
const Color kMapBg    = FromRgb(22, 28, 38);
const Color kRing     = FromRgb(90, 100, 115);
const Color kRingText = FromRgb(170, 180, 195);
const Color kTrack    = FromRgb(170, 170, 175);
const Color kWhite    = FromRgb(240, 240, 240);
const Color kRed      = FromRgb(230, 40, 40);
const Color kGreen    = FromRgb(40, 210, 80);
const Color kYellow   = FromRgb(240, 210, 40);
const Color kAmber    = FromRgb(245, 170, 30);
const Color kDarkText = FromRgb(15, 15, 15);
const Color kBannerHold  = FromRgb(160, 30, 30);
const Color kBannerDrop  = FromRgb(20, 120, 40);
const Color kBannerNorm  = FromRgb(25, 40, 80);

double HRange(const core::EnuPoint& a, const core::EnuPoint& b) {
    return std::hypot(b.e - a.e, b.n - a.n);
}

// Compass bearing (deg, 0 = North, CW+) from a to b.
double BearingDeg(const core::EnuPoint& a, const core::EnuPoint& b) {
    double d = std::atan2(b.e - a.e, b.n - a.n) * 180.0 / kPi;
    if (d < 0) d += 360.0;
    return d;
}

// Rotate a unit-ish ENU direction into screen space for a heading-up map:
// forward = e*cos(yaw) + n*sin(yaw), right = e*sin(yaw) - n*cos(yaw);
// screen x grows right, y grows down.
void DirectionToScreen(double yaw, double de, double dn, double* dx, double* dy) {
    const double forward = de * std::cos(yaw) + dn * std::sin(yaw);
    const double right = de * std::sin(yaw) - dn * std::cos(yaw);
    *dx = right;
    *dy = -forward;
}

void ArrowHead(Frame& f, int tipx, int tipy, double dx, double dy, int size, const Color& c) {
    // Filled triangle: apex at (tipx,tipy), base two points behind it.
    const double len = std::hypot(dx, dy);
    if (len < 1e-6) return;
    const double ux = dx / len, uy = dy / len;
    const int bx = tipx - static_cast<int>(ux * size);
    const int by = tipy - static_cast<int>(uy * size);
    const int px = static_cast<int>(-uy * size * 0.6);
    const int py = static_cast<int>(ux * size * 0.6);
    FilledTriangle(f, tipx, tipy, bx + px, by + py, bx - px, by - py, c);
}

std::string TrimToWidth(const std::string& s, int scale, int px) {
    const int max_chars = px / (kGlyphPx * std::max(1, scale));
    if (max_chars <= 0) return {};
    return s.size() <= static_cast<std::size_t>(max_chars) ? s : s.substr(0, max_chars);
}

}  // namespace

SightRenderer::SightRenderer(SightOptions opts) : opts_(opts) {}

void SightRenderer::WorldToMap(const SightState& s, const SightLayout& l, double e, double n,
                               int* px, int* py) {
    const double de = e - s.aircraft.e;
    const double dn = n - s.aircraft.n;
    double dx, dy;
    DirectionToScreen(s.aircraft_yaw_rad, de, dn, &dx, &dy);
    *px = l.map_cx + static_cast<int>(std::lround(dx / l.m_per_px));
    *py = l.map_cy + static_cast<int>(std::lround(dy / l.m_per_px));
}

const SightLayout& SightRenderer::Render(const SightState& s, Frame* out) {
    if (out->width != opts_.width || out->height != opts_.height ||
        out->y.size() != static_cast<std::size_t>(opts_.width) * opts_.height) {
        *out = MakeFrame(opts_.width, opts_.height);
    }

    const double sx = opts_.width / 1280.0;
    const double sy = opts_.height / 720.0;
    const int banner_h = static_cast<int>(64 * sy);

    // ---- range with hysteresis ------------------------------------------
    double maxd = 0.0;
    if (s.target_valid) maxd = HRange(s.aircraft, s.target);
    if (s.impact_valid) maxd = std::max(maxd, HRange(s.aircraft, s.impact_if_released_now));
    const auto& steps = RangeSteps();
    const auto pick = [&steps](double d) {
        for (double r : steps) {
            if (d <= 0.8 * r) return r;
        }
        return steps.back();
    };
    if (!s.target_valid && !s.impact_valid) {
        range_m_ = 50.0;
    } else if (maxd > 0.85 * range_m_ || maxd < 0.35 * range_m_) {
        range_m_ = pick(maxd);
    }

    layout_.range_m = range_m_;
    // The banner owns the top band and a caution line may appear under it;
    // reserve both rows whether or not a caution is showing so the map
    // square (outer ring, ring labels, "N") always clears them and never
    // moves when a caution appears.
    const int caution_h = static_cast<int>(28 * sy);
    const int map_pad = static_cast<int>(14 * sx);
    const int map_margin = static_cast<int>(6 * sy);
    const int map_top = banner_h + caution_h + map_margin;
    const int avail_half =
        (opts_.height - map_top - map_margin - 2 * map_pad) / 2;
    layout_.map_cx = static_cast<int>(std::lround(800 * sx));
    layout_.map_radius_px =
        std::min(static_cast<int>(std::lround(300 * sy)), avail_half);
    layout_.map_cy = map_top + map_pad + layout_.map_radius_px;
    layout_.m_per_px = range_m_ / layout_.map_radius_px;
    layout_.target_drawn = false;
    layout_.impact_drawn = false;
    layout_.target_px = layout_.target_py = 0;
    layout_.impact_px = layout_.impact_py = 0;

    const int cx = layout_.map_cx;
    const int cy = layout_.map_cy;
    const int rr = layout_.map_radius_px;

    // ---- background ------------------------------------------------------
    Fill(*out, kBg);

    // ---- map square + rings ----------------------------------------------
    const int pad = map_pad;
    FillRect(*out, cx - rr - pad, cy - rr - pad, 2 * (rr + pad), 2 * (rr + pad), kMapBg);
    Circle(*out, cx, cy, rr, 1, kRing);
    Circle(*out, cx, cy, rr / 2, 1, kRing);

    // Ring distance labels just inside each ring at 35 deg right of up —
    // clear of the banner/caution band above and the centre markers below.
    {
        const double la = 35.0 * kPi / 180.0;
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.0fm", 0.5 * range_m_);
        Text(*out, cx + static_cast<int>((rr / 2 - 12) * std::sin(la)),
             cy - static_cast<int>((rr / 2 - 12) * std::cos(la)), 1, buf, kRingText);
        std::snprintf(buf, sizeof(buf), "%.0fm", range_m_);
        Text(*out, cx + static_cast<int>((rr - 14) * std::sin(la)),
             cy - static_cast<int>((rr - 14) * std::cos(la)), 1, buf, kRingText);
    }

    // "N" just inside the outer ring at true north.
    {
        double dx, dy;
        DirectionToScreen(s.aircraft_yaw_rad, 0.0, 1.0, &dx, &dy);
        const int nx = cx + static_cast<int>(dx * (rr - 16));
        const int ny = cy + static_cast<int>(dy * (rr - 16));
        Text(*out, nx - 8, ny - 8, 2, "N", kWhite);
    }

    // ---- ground track: dashed line along the velocity to the map edge ------
    if (s.track_valid) {
        double dx, dy;
        // Compass bearing -> ENU direction (sin, cos), then heading-up.
        DirectionToScreen(s.aircraft_yaw_rad, std::sin(s.track_bearing_rad),
                          std::cos(s.track_bearing_rad), &dx, &dy);
        const double dlen = std::hypot(dx, dy);
        if (dlen > 1e-6) {
            dx /= dlen;
            dy /= dlen;
            for (int d = 22; d < rr; d += 20) {
                const int seg = std::min(12, rr - d);
                Line(*out, cx + static_cast<int>(dx * d), cy + static_cast<int>(dy * d),
                     cx + static_cast<int>(dx * (d + seg)), cy + static_cast<int>(dy * (d + seg)),
                     1, kTrack);
            }
        }
    }

    // Marker positions first (clamped to the ring when off-map), so the
    // miss line can be drawn underneath both markers.
    bool target_clamped = false, impact_clamped = false;
    double target_ux = 0, target_uy = 0, impact_ux = 0, impact_uy = 0;
    if (s.target_valid) {
        int px, py;
        WorldToMap(s, layout_, s.target.e, s.target.n, &px, &py);
        const double dpx = std::hypot(px - cx, py - cy);
        if (dpx > rr) {
            target_clamped = true;
            target_ux = (px - cx) / dpx;
            target_uy = (py - cy) / dpx;
            px = cx + static_cast<int>(target_ux * rr);
            py = cy + static_cast<int>(target_uy * rr);
        }
        layout_.target_drawn = true;
        layout_.target_px = px;
        layout_.target_py = py;
    }
    if (s.impact_valid) {
        int px, py;
        WorldToMap(s, layout_, s.impact_if_released_now.e, s.impact_if_released_now.n, &px, &py);
        const double dpx = std::hypot(px - cx, py - cy);
        if (dpx > rr) {
            impact_clamped = true;
            impact_ux = (px - cx) / dpx;
            impact_uy = (py - cy) / dpx;
            px = cx + static_cast<int>(impact_ux * rr);
            py = cy + static_cast<int>(impact_uy * rr);
        }
        layout_.impact_drawn = true;
        layout_.impact_px = px;
        layout_.impact_py = py;
    }

    // Miss line + distance at its midpoint — under the markers.
    if (layout_.target_drawn && layout_.impact_drawn) {
        Line(*out, layout_.impact_px, layout_.impact_py, layout_.target_px, layout_.target_py, 1,
             kWhite);
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.1fm", s.miss_now_m);
        const int mx = (layout_.impact_px + layout_.target_px) / 2 + 6;
        const int my = (layout_.impact_py + layout_.target_py) / 2 - 6;
        Text(*out, mx, my, 1, buf, kWhite);
    }

    // ---- target: red bullseye + acceptable-miss ring, or a ring arrowhead --
    if (layout_.target_drawn) {
        const int px = layout_.target_px, py = layout_.target_py;
        if (target_clamped) {
            ArrowHead(*out, px, py, target_ux, target_uy, 18, kRed);
        } else {
            Circle(*out, px, py, 12, 2, kRed);
            Circle(*out, px, py, 5, 1, kRed);
            Line(*out, px - 12, py, px + 12, py, 2, kRed);
            Line(*out, px, py - 12, px, py + 12, 2, kRed);
            Text(*out, px + 16, py - 24, 2, "TGT", kRed);
            const int acc_r = static_cast<int>(s.target_radius_m / layout_.m_per_px + 0.5);
            if (acc_r > 3) Circle(*out, px, py, acc_r, 1, kGreen);
        }
    }

    // ---- impact: thick cross in a p50 circle + thin p90 circle --------------
    if (layout_.impact_drawn) {
        const int px = layout_.impact_px, py = layout_.impact_py;
        const Color& mc = s.on_target_now ? kGreen : kYellow;
        if (impact_clamped) {
            ArrowHead(*out, px, py, impact_ux, impact_uy, 18, mc);
        } else {
            const int r50 = std::max(8, static_cast<int>(s.p50_m / layout_.m_per_px + 0.5));
            const int r90 = static_cast<int>(s.p90_m / layout_.m_per_px + 0.5);
            Line(*out, px - r50, py, px + r50, py, 3, mc);
            Line(*out, px, py - r50, px, py + r50, 3, mc);
            Circle(*out, px, py, r50, 2, mc);
            if (r90 > r50) Circle(*out, px, py, r90, 1, mc);
            Text(*out, px + 16, py + r50 + 6, 2, "IMPACT", mc);
        }
    }

    // ---- aircraft chevron ---------------------------------------------------
    const int cs = static_cast<int>(14 * sy);
    FilledTriangle(*out, cx, cy - cs, cx - cs * 3 / 4, cy + cs * 3 / 4, cx + cs * 3 / 4,
                   cy + cs * 3 / 4, kWhite);

    // ---- banner --------------------------------------------------------------
    std::string banner = s.banner;
    if (banner.empty()) banner = s.target_valid ? "DROPPPOINT" : "-- NO TARGET";
    Color banner_bg = kBannerNorm;
    if (s.hard_hold) banner_bg = kBannerHold;
    else if (banner.rfind(">> DROP", 0) == 0) banner_bg = kBannerDrop;
    FillRect(*out, 0, 0, opts_.width, banner_h, banner_bg);
    {
        const int scale = 3;
        const std::string t = TrimToWidth(banner, scale, opts_.width - 20);
        const int ty = std::max(0, (banner_h - kGlyphPx * scale) / 2);
        Text(*out, 10, ty, scale, t, kWhite);
    }
    if (!s.caution.empty()) {
        const int ah = caution_h;
        FillRect(*out, 0, banner_h, opts_.width, ah, kAmber);
        Text(*out, 10, banner_h + (ah - kGlyphPx * 2) / 2, 2,
             TrimToWidth(s.caution, 2, opts_.width - 20), kDarkText);
    }

    // ---- left panel ----------------------------------------------------------
    const int panel_x = static_cast<int>(16 * sx);
    const int scale = 2;
    const int row_h = static_cast<int>(30 * sy);
    int py = banner_h + static_cast<int>((s.caution.empty() ? 46 : 60) * sy);
    char buf[64];

    const int panel_w = static_cast<int>(420 * sx);
    const auto row = [&](const char* text) {
        Text(*out, panel_x, py, scale, TrimToWidth(text, scale, panel_w), kWhite);
        py += row_h;
    };

    if (s.height_valid) std::snprintf(buf, sizeof(buf), "HGT %.0f m", s.height_above_target_m);
    else std::snprintf(buf, sizeof(buf), "HGT --");
    row(buf);

    if (s.target_valid) {
        std::snprintf(buf, sizeof(buf), "RNG %.0f m", HRange(s.aircraft, s.target));
        row(buf);
        std::snprintf(buf, sizeof(buf), "BRG %.0f", BearingDeg(s.aircraft, s.target));
        row(buf);
    } else {
        row("RNG --");
        row("BRG --");
    }

    std::snprintf(buf, sizeof(buf), "GS %.1f m/s", s.ground_speed_mps);
    row(buf);
    if (s.impact_valid) {
        std::snprintf(buf, sizeof(buf), "FALL %.1f s", s.fall_time_s);
        row(buf);
        std::snprintf(buf, sizeof(buf), "MISS NOW %.1f m", s.miss_now_m);
        row(buf);
        std::snprintf(buf, sizeof(buf), "CEP %.1f m", s.p50_m);
        row(buf);
    } else {
        row("FALL --");
        row("MISS NOW --");
        row("CEP --");
    }
    if (!s.hover_mode) {
        if (s.impact_valid) {
            std::snprintf(buf, sizeof(buf), "XTRK %.1f m", s.predicted_miss_m);
            row(buf);
        } else {
            row("XTRK --");
        }
    }
    row(s.auto_mode ? "MODE AUTO" : "MODE MANUAL");
    if (!s.payload_name.empty()) row(TrimToWidth(s.payload_name, scale, panel_w).c_str());

    // ---- wind inset (bottom-left) -------------------------------------------
    {
        const int ix = static_cast<int>(120 * sx);
        const int iy = opts_.height - static_cast<int>(160 * sy);
        const int ir = static_cast<int>(55 * sy);
        Circle(*out, ix, iy, ir, 2, kRing);
        char wbuf[64];
        if (s.wind_valid && s.wind_speed_mps >= 0.3) {
            // Direction the wind blows TOWARD = FROM bearing + 180 deg.
            const double from_math = kPi / 2.0 - s.wind_from_bearing_rad;  // compass -> ENU math
            const double toward = from_math + kPi;
            double dx, dy;
            DirectionToScreen(s.aircraft_yaw_rad, std::cos(toward), std::sin(toward), &dx, &dy);
            const int tx = ix + static_cast<int>(dx * (ir - 4));
            const int ty = iy + static_cast<int>(dy * (ir - 4));
            Line(*out, ix, iy, tx, ty, 3, kYellow);
            ArrowHead(*out, tx, ty, dx, dy, 12, kYellow);
            double from_deg = std::fmod(s.wind_from_bearing_rad * 180.0 / kPi, 360.0);
            if (from_deg < 0.0) from_deg += 360.0;
            if (from_deg >= 359.95) from_deg = 0.0;
            std::snprintf(wbuf, sizeof(wbuf), "WIND %.1f m/s FROM %.0f", s.wind_speed_mps, from_deg);
        } else if (s.wind_valid) {
            std::snprintf(wbuf, sizeof(wbuf), "WIND CALM");
        } else {
            std::snprintf(wbuf, sizeof(wbuf), "WIND --");
        }
        // Scale-2 text, left-aligned in the panel under the circle.
        const int wy = iy + ir + 8;
        Text(*out, panel_x, wy, 2, TrimToWidth(wbuf, 2, panel_w), kWhite);
        if (s.wind_valid && s.wind_speed_mps >= 0.3 && s.gust_sigma_mps >= 0.05) {
            std::snprintf(wbuf, sizeof(wbuf), "GUST %.1f", s.gust_sigma_mps);
            Text(*out, panel_x, wy + 20, 2, TrimToWidth(wbuf, 2, panel_w), kWhite);
        }
    }

    return layout_;
}

}  // namespace droppoint::sight
