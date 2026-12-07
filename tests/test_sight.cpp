// tests/test_sight.cpp
//
// The DJI-free sight renderer: drawing primitives clip and land where told,
// the heading-up map geometry is right in both yaw quadrants, marker colours
// follow the release window, the range scale quantises and hysterises as
// specified, off-map markers clamp to the ring, the PNG writer emits a
// structurally valid file, and the guidance loop fills SightState for real.
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "test_framework.h"

#include "app/external_operator_release.h"
#include "app/guidance_loop.h"
#include "core/geodesy.h"
#include "core/math_constants.h"
#include "sight/draw.h"
#include "sight/frame.h"
#include "sight/png_writer.h"
#include "sight/sight_feed.h"
#include "sight/sight_renderer.h"
#include "sight/sight_state.h"
#include "sim/scenario.h"
#include "sim/scripted_pilot.h"
#include "sim/sim_hal.h"
#include "sim/sim_world.h"

namespace {

using droppoint::sight::Color;
using droppoint::sight::Frame;
using droppoint::sight::FromRgb;
using droppoint::sight::MakeFrame;
using droppoint::sight::SightRenderer;
using droppoint::sight::SightState;
using droppoint::sight::SightOptions;

constexpr double kPi = droppoint::core::kPi;

const Color kWhite = FromRgb(240, 240, 240);
const Color kRed = FromRgb(230, 40, 40);
const Color kGreen = FromRgb(40, 210, 80);
const Color kYellow = FromRgb(240, 210, 40);

std::array<int, 3> RgbAt(const Frame& f, int x, int y) {
    const double yy = f.y[static_cast<std::size_t>(y) * f.width + x];
    const double uu = f.u[static_cast<std::size_t>(y / 2) * (f.width / 2) + x / 2] - 128.0;
    const double vv = f.v[static_cast<std::size_t>(y / 2) * (f.width / 2) + x / 2] - 128.0;
    return {static_cast<int>(yy + 1.402 * vv),
            static_cast<int>(yy - 0.344136 * uu - 0.714136 * vv),
            static_cast<int>(yy + 1.772 * uu)};
}

bool LooksRed(const std::array<int, 3>& p) { return p[0] > 160 && p[1] < 110 && p[2] < 110; }
bool LooksGreen(const std::array<int, 3>& p) { return p[1] > 140 && p[0] < 140 && p[2] < 140; }
bool LooksYellow(const std::array<int, 3>& p) { return p[0] > 160 && p[1] > 140 && p[2] < 120; }

void RequireNear(double got, double want, double tol, const char* what) {
    if (std::fabs(got - want) > tol) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "%s: got %.3f want %.3f", what, got, want);
        throw droppoint::test::Failure(buf);
    }
}

void Require(bool cond, const char* what) {
    if (!cond) throw droppoint::test::Failure(what);
}

SightState BaseState() {
    SightState s;
    s.aircraft_valid = true;
    s.aircraft = {0, 0, 50};
    s.aircraft_yaw_rad = kPi / 2;  // nose north
    s.ground_speed_mps = 0.0;
    s.height_valid = true;
    s.height_above_target_m = 50;
    return s;
}

TEST_CASE("Sight draw: FillRect writes exactly its rectangle") {
    Frame f = MakeFrame(64, 32);
    droppoint::sight::Fill(f, FromRgb(0, 0, 0));
    const Color c = FromRgb(200, 100, 50);
    droppoint::sight::FillRect(f, 10, 6, 20, 8, c);
    for (int y = 0; y < f.height; ++y) {
        for (int x = 0; x < f.width; ++x) {
            const bool inside = x >= 10 && x < 30 && y >= 6 && y < 14;
            const std::uint8_t got = f.y[static_cast<std::size_t>(y) * f.width + x];
            if (inside) {
                Require(got == c.y, "FillRect pixel inside rect not set");
            } else {
                Require(got == 0, "FillRect wrote outside its rect");
            }
        }
    }
}

TEST_CASE("Sight draw: Line endpoints are set") {
    Frame f = MakeFrame(64, 32);
    droppoint::sight::Fill(f, FromRgb(0, 0, 0));
    const Color c = FromRgb(250, 0, 0);
    droppoint::sight::Line(f, 5, 4, 40, 20, 1, c);
    Require(f.y[4 * f.width + 5] == c.y, "Line start pixel not set");
    Require(f.y[20 * f.width + 40] == c.y, "Line end pixel not set");
}

TEST_CASE("Sight draw: Text stays inside its bounding box") {
    Frame f = MakeFrame(128, 64);
    droppoint::sight::Fill(f, FromRgb(0, 0, 0));
    const std::string s = "HELLO";
    const int scale = 2, x0 = 10, y0 = 8;
    droppoint::sight::Text(f, x0, y0, scale, s, kWhite);
    const int w = droppoint::sight::TextWidth(scale, s);
    Require(w == 5 * 8 * scale, "TextWidth wrong");
    const std::uint8_t lit = kWhite.y;
    bool any = false;
    for (int y = 0; y < f.height; ++y) {
        for (int x = 0; x < f.width; ++x) {
            if (f.y[static_cast<std::size_t>(y) * f.width + x] == lit) {
                any = true;
                Require(x >= x0 && x < x0 + w && y >= y0 && y < y0 + 8 * scale,
                        "Text pixel outside bounding box");
            }
        }
    }
    Require(any, "Text drew nothing");
}

TEST_CASE("Sight draw: off-frame drawing clips without crashing") {
    Frame f = MakeFrame(32, 16);
    droppoint::sight::FillRect(f, -20, -20, 15, 15, kWhite);
    droppoint::sight::FillRect(f, 30, 14, 20, 20, kWhite);
    droppoint::sight::Line(f, -100, -100, -10, -10, 3, kWhite);
    droppoint::sight::Line(f, -5, 8, 40, 8, 2, kWhite);
    droppoint::sight::Circle(f, -30, -30, 10, 2, kWhite);
    droppoint::sight::FilledCircle(f, 100, 100, 20, kWhite);
    droppoint::sight::FilledTriangle(f, -50, -50, -10, -30, -20, -5, kWhite);
    droppoint::sight::Text(f, -100, -100, 3, "X", kWhite);
    droppoint::sight::Text(f, 0, -20, 2, "Y", kWhite);
    // Reaching here is the pass.
}

TEST_CASE("Sight map: yaw=+90 geometry, range and marker pixels") {
    SightState s = BaseState();
    s.target_valid = true;
    s.target = {0, 20, 0};
    s.target_radius_m = 3;
    s.impact_valid = true;
    s.impact_if_released_now = {5, 0, 0};
    s.miss_now_m = std::hypot(5.0, 20.0);

    SightRenderer r;
    Frame f;
    const auto& l = r.Render(s, &f);
    RequireNear(l.range_m, 50, 0.01, "range for 20 m target");

    const double mpp = l.m_per_px;
    RequireNear(l.target_px, l.map_cx, 1.5, "target x (straight above)");
    RequireNear(l.target_py, l.map_cy - 20.0 / mpp, 1.5, "target y above centre");
    RequireNear(l.impact_px, l.map_cx + 5.0 / mpp, 1.5, "impact x right of centre");
    RequireNear(l.impact_py, l.map_cy, 1.5, "impact y");
}

TEST_CASE("Sight map: yaw=0 puts north left and east up") {
    SightState s = BaseState();
    s.aircraft_yaw_rad = 0.0;  // nose east
    s.target_valid = true;
    s.target = {0, 20, 0};
    s.impact_valid = true;
    s.impact_if_released_now = {5, 0, 0};

    SightRenderer r;
    Frame f;
    const auto& l = r.Render(s, &f);
    Require(l.target_px < l.map_cx - 20, "target must be left of centre with nose east");
    RequireNear(l.target_py, l.map_cy, 1.5, "target y centred");
    Require(l.impact_py < l.map_cy - 10, "impact must be above centre with nose east");
    RequireNear(l.impact_px, l.map_cx, 1.5, "impact x centred");
}

TEST_CASE("Sight map: impact colour follows miss-now, not the release window") {
    SightState s = BaseState();
    s.target_valid = true;
    s.target = {0, 30, 0};
    s.target_radius_m = 3.0;
    s.impact_valid = true;
    s.impact_if_released_now = {0, -5, 0};  // clear of the centre chevron
    s.miss_now_m = 35.0;
    s.on_target_now = false;
    s.release_window_open = true;  // run-in corridor open — must NOT green the marker

    SightRenderer r;
    Frame f;
    const auto& l = r.Render(s, &f);
    Require(LooksYellow(RgbAt(f, l.impact_px, l.impact_py)),
            "impact must be yellow when miss_now exceeds radius despite release_window_open");
    Require(LooksRed(RgbAt(f, l.target_px, l.target_py)), "target centre not red");

    // On target now: green regardless of release_window_open.
    s.target = {0, -3, 0};
    s.impact_if_released_now = {0, -5, 0};
    s.miss_now_m = 2.0;
    s.on_target_now = true;
    s.release_window_open = false;
    const auto& l2 = r.Render(s, &f);
    Require(LooksGreen(RgbAt(f, l2.impact_px, l2.impact_py)),
            "impact must be green when miss_now inside radius");
}

TEST_CASE("Sight banner: colour from hard_hold / >> DROP prefix only") {
    SightState s = BaseState();
    s.release_window_open = true;  // must not turn the banner green by itself
    s.banner = ">> MANUAL T-27.5s";
    SightRenderer r;
    Frame f;
    r.Render(s, &f);
    const auto bg = RgbAt(f, 1200, 32);
    Require(bg[2] > bg[0] && bg[2] > 60 && bg[0] < 80, "normal banner not dark blue");

    s.banner = ">> DROP IN 2";
    r.Render(s, &f);
    const auto g = RgbAt(f, 1200, 32);
    Require(g[1] > g[0] && g[1] > 90 && g[0] < 80, "drop banner not green");

    s.hard_hold = true;
    s.banner = "XX HOLD - ABORT";
    r.Render(s, &f);
    const auto rd = RgbAt(f, 1200, 32);
    Require(rd[0] > 120 && rd[1] < 80 && rd[2] < 80, "hold banner not red");
}

TEST_CASE("Sight wind: calm prints WIND CALM and draws no arrow") {
    SightState s = BaseState();
    s.wind_valid = true;
    s.wind_speed_mps = 0.1;
    s.wind_from_bearing_rad = 4.71;  // ~270 deg
    SightRenderer r;
    Frame f;
    r.Render(s, &f);
    // Inset circle centre/radius (same constants as the renderer, 1280x720).
    const int ix = 120, iy = 720 - 160, ir = 55;
    for (int y = iy - ir; y <= iy + ir; ++y) {
        for (int x = ix - ir; x <= ix + ir; ++x) {
            if (std::hypot(x - ix, y - iy) <= ir) {
                Require(!LooksYellow(RgbAt(f, x, y)), "calm wind drew arrow pixels");
            }
        }
    }
}

TEST_CASE("Sight map: ground track line follows track_valid") {
    SightState s = BaseState();
    s.aircraft_yaw_rad = kPi / 2;  // nose north
    s.track_valid = true;
    s.track_bearing_rad = 0.0;  // moving north -> straight up on the map
    SightRenderer r;
    Frame f;
    const auto& l = r.Render(s, &f);

    // Track grey is ~170 — dimmer than white markers/text (240) and the N
    // marker, brighter than the ring grey (<=115).
    auto greyish = [](const std::array<int, 3>& p) {
        return p[0] > 140 && p[0] < 210 && std::abs(p[0] - p[1]) < 40 &&
               std::abs(p[1] - p[2]) < 60;
    };
    bool found = false;
    for (int d = 30; d < l.map_radius_px - 5; ++d) {
        const auto p = RgbAt(f, l.map_cx, l.map_cy - d);  // straight above centre
        if (greyish(p)) found = true;
    }
    Require(found, "track line pixels not found along the track direction");

    s.track_valid = false;
    r.Render(s, &f);
    found = false;
    for (int d = 30; d < l.map_radius_px - 5; ++d) {
        const auto p = RgbAt(f, l.map_cx, l.map_cy - d);
        if (greyish(p)) found = true;
    }
    Require(!found, "track pixels drawn with track_valid false");
}

TEST_CASE("Sight map: no target draws neither marker nor warning colours") {
    SightState s = BaseState();
    SightRenderer r;
    Frame f;
    const auto& l = r.Render(s, &f);
    Require(!l.target_drawn, "target_drawn with no target");
    Require(!l.impact_drawn, "impact_drawn with no target");
    for (int y = l.map_cy - l.map_radius_px; y <= l.map_cy + l.map_radius_px; ++y) {
        for (int x = l.map_cx - l.map_radius_px; x <= l.map_cx + l.map_radius_px; ++x) {
            const auto p = RgbAt(f, x, y);
            Require(!LooksRed(p) && !LooksYellow(p), "marker colour inside empty map");
        }
    }
}

TEST_CASE("Sight map: range quantises and hysterises") {
    SightState s = BaseState();
    s.target_valid = true;
    SightRenderer r;
    Frame f;

    s.target = {300, 0, 0};
    RequireNear(r.Render(s, &f).range_m, 500, 0.01, "300 m -> 500");

    s.target = {190, 0, 0};
    RequireNear(r.Render(s, &f).range_m, 500, 0.01, "190 m must stay 500");

    s.target = {150, 0, 0};
    RequireNear(r.Render(s, &f).range_m, 200, 0.01, "150 m must drop to 200");

    s.target = {175, 0, 0};
    RequireNear(r.Render(s, &f).range_m, 500, 0.01, "175 m must rise to 500");
}

TEST_CASE("Sight map: far marker clamps to the outer ring") {
    SightState s = BaseState();
    s.target_valid = true;
    s.target = {5000, 0, 0};  // 5000 m east; nose north -> right edge
    SightRenderer r;
    Frame f;
    const auto& l = r.Render(s, &f);
    Require(l.target_drawn, "far target not drawn");
    const double d = std::hypot(l.target_px - l.map_cx, l.target_py - l.map_cy);
    RequireNear(d, l.map_radius_px, 2.0, "clamped marker distance from centre");
}

TEST_CASE("Sight map: caution band never covers the ring or the N marker") {
    // With a caution line shown, the amber band must not paint over the top
    // of the map: no map-square/ring pixel may lie inside the banner +
    // caution rows, and the "N" glyph block must sit below them.
    for (const SightOptions opts : {SightOptions{1280, 720}, SightOptions{960, 540}}) {
        const double sy = opts.height / 720.0;
        const int banner_h = static_cast<int>(64 * sy);
        const int caution_h = static_cast<int>(28 * sy);
        const int band_bottom = banner_h + caution_h;  // first free row

        SightState s = BaseState();  // yaw = nose north -> N sits at the top
        s.caution = "LOW BATTERY - WIND NEAR LIMIT";
        s.target_valid = true;
        s.target = {0, 20, 0};
        s.impact_valid = true;
        s.impact_if_released_now = {5, 0, 0};

        SightRenderer r(opts);
        Frame f;
        const auto& l = r.Render(s, &f);
        char what[128];
        std::snprintf(what, sizeof(what), "map square clears bands (%dx%d)",
                      opts.width, opts.height);
        Require(l.map_cy - l.map_radius_px - static_cast<int>(14 * sy) >= band_bottom,
                what);

        // Pixel-level: the banner/caution rows contain only banner, amber and
        // their text colours — never map-square or ring luma.
        const int mapbg_y = FromRgb(22, 28, 38).y;
        const int ring_y = FromRgb(90, 100, 115).y;
        for (int y = 0; y < band_bottom; ++y) {
            for (int x = 0; x < f.width; ++x) {
                const int yy = f.y[static_cast<std::size_t>(y) * f.width + x];
                Require(std::abs(yy - mapbg_y) > 4 && std::abs(yy - ring_y) > 6,
                        "map pixel inside banner/caution rows");
            }
        }

        // The N block (glyph at map north, just inside the outer ring, drawn
        // 8 px up/left of its anchor) must lie entirely below the bands and
        // actually contain lit pixels.
        const int nx = l.map_cx;
        const int ny = l.map_cy - (l.map_radius_px - 16);  // north = up
        Require(ny - 8 >= band_bottom, "N glyph overlaps the bands");
        int lit = 0;
        for (int y = ny - 8; y < ny + 8; ++y) {
            for (int x = nx - 8; x < nx + 8; ++x) {
                if (f.y[static_cast<std::size_t>(y) * f.width + x] > 200) ++lit;
            }
        }
        Require(lit > 0, "N glyph drew nothing");
    }
}

// --- PNG -----------------------------------------------------------------

std::uint32_t Crc32(const std::uint8_t* d, std::size_t n) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i) {
        crc ^= d[i];
        for (int k = 0; k < 8; ++k) crc = (crc & 1) ? (0xEDB88320u ^ (crc >> 1)) : (crc >> 1);
    }
    return crc ^ 0xFFFFFFFFu;
}

std::uint32_t Adler32(const std::uint8_t* d, std::size_t n) {
    std::uint32_t a = 1, b = 0;
    for (std::size_t i = 0; i < n; ++i) {
        a = (a + d[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

std::uint32_t Be32(const std::uint8_t* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

TEST_CASE("Sight PNG: structure, chunk CRCs and zlib Adler-32 verify") {
    Frame f = MakeFrame(64, 32);
    droppoint::sight::Fill(f, FromRgb(30, 60, 90));
    droppoint::sight::FillRect(f, 4, 4, 20, 10, kRed);
    const std::vector<std::uint8_t> png = droppoint::sight::EncodePng(f);

    const std::uint8_t sig[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    Require(png.size() > 8 && std::memcmp(png.data(), sig, 8) == 0, "bad PNG signature");

    bool saw_ihdr = false, saw_idat = false, saw_iend = false;
    std::vector<std::uint8_t> z;
    std::size_t pos = 8;
    while (pos + 8 <= png.size()) {
        const std::uint32_t len = Be32(&png[pos]);
        Require(pos + 12 + len <= png.size(), "chunk overruns file");
        const std::string type(reinterpret_cast<const char*>(&png[pos + 4]), 4);
        Require(Be32(&png[pos + 8 + len]) == Crc32(&png[pos + 4], 4 + len), "chunk CRC mismatch");
        if (type == "IHDR") {
            saw_ihdr = true;
            Require(Be32(&png[pos + 8]) == 64 && Be32(&png[pos + 12]) == 32,
                    "IHDR width/height wrong");
        } else if (type == "IDAT") {
            saw_idat = true;
            z.insert(z.end(), png.begin() + pos + 8, png.begin() + pos + 8 + len);
        } else if (type == "IEND") {
            saw_iend = true;
            Require(len == 0, "IEND not empty");
        }
        pos += 12 + len;
    }
    Require(saw_ihdr && saw_idat && saw_iend, "missing required chunk");

    // zlib: stored blocks only (our writer), Adler-32 trailer.
    Require(z.size() >= 6 && z[0] == 0x78, "bad zlib header");
    std::vector<std::uint8_t> raw;
    std::size_t zp = 2;
    bool last = false;
    while (!last) {
        Require(zp + 5 <= z.size() - 4, "stored block header truncated");
        const std::uint8_t hdr = z[zp];
        last = (hdr & 1) != 0;
        Require((hdr & 0x06) == 0, "non-stored deflate block");
        const std::uint16_t n = static_cast<std::uint16_t>(z[zp + 1] | (z[zp + 2] << 8));
        const std::uint16_t nn = static_cast<std::uint16_t>(z[zp + 3] | (z[zp + 4] << 8));
        Require(static_cast<std::uint16_t>(~n) == nn, "stored block NLEN mismatch");
        zp += 5;
        Require(zp + n <= z.size() - 4, "stored block data truncated");
        raw.insert(raw.end(), z.begin() + zp, z.begin() + zp + n);
        zp += n;
    }
    Require(zp + 4 == z.size(), "trailing bytes after Adler-32");
    Require(Be32(&z[zp]) == Adler32(raw.data(), raw.size()), "Adler-32 mismatch");
    Require(raw.size() == static_cast<std::size_t>(f.height) * (1 + 3 * f.width),
            "decompressed size wrong");
}

// --- guidance hook --------------------------------------------------------

TEST_CASE("Sight guidance hook: LastSight filled while armed in the hover scenario") {
    using namespace droppoint;
    auto scenario_cfg = sim::ParseScenarioName("hover");
    core::PayloadProfile payload;
    payload.name = "sim-medical-pack";
    payload.mass_kg = 1.5;
    payload.cda_free = 0.03;
    payload.min_release_agl_m = 10.0;
    payload.max_release_agl_m = 120.0;
    payload.crosswind_limit_mps = 12.0;
    payload.target_radius_m = 3.0;
    payload.mechanism_delay_s = 0.15;
    scenario_cfg.payload_mass_kg = payload.mass_kg;

    auto world = std::make_shared<sim::SimWorld>(scenario_cfg);
    sim::SimTelemetry telemetry(world);
    sim::SimGimbal gimbal(world);
    sim::SimRangefinder rangefinder(world);
    sim::SimDisplay display;
    sim::SimAudio audio;
    sim::SimLiveview liveview;
    sim::SimRelease release;
    core::projection::Intrinsics intr;
    intr.image_width_px = 1920;
    intr.image_height_px = 1080;
    intr.hfov_rad = 60.0 * core::kPi / 180.0;
    intr.vfov_rad = 35.0 * core::kPi / 180.0;
    intr.c_x = 960;
    intr.c_y = 540;
    sim::SimCrosshairTargetSource crosshair(world, intr);

    app::GuidanceLoopConfig config;
    config.payload = payload;
    config.payloads = {payload};
    config.origin = core::geodesy::MakeEnuOrigin(core::LatLonAlt{47.6062, -122.3321, 30.0});
    config.dem_fn = [&world](double lat, double lon) -> std::optional<double> {
        return world->GroundElevationAt(lat, lon);
    };
    config.wind_alpha = 0.14;
    config.aircraft_mass_kg = scenario_cfg.aircraft_mass_kg;
    config.onboard_equipment_kg = scenario_cfg.onboard_equipment_kg;
    config.wind.total_mass_kg = scenario_cfg.aircraft_mass_kg +
                                scenario_cfg.onboard_equipment_kg + payload.mass_kg;
    config.wind.cda_airframe = scenario_cfg.cda_airframe;

    app::GuidanceLoop loop(telemetry, gimbal, rangefinder, display, audio, liveview, release,
                           {&crosshair}, config);
    sim::ScriptedPilot pilot(world, &crosshair, sim::ScriptedPilot::Plan::kHoverManual,
                           payload.mechanism_delay_s);

    bool saw_armed = false;
    core::Solution solution;
    for (int step = 0; step < 600 && !saw_armed; ++step) {
        world->Step(0.1);
        app::GuidanceLoop::CycleInputs in = pilot.Tick(solution, loop.Mission());
        in.now_us = world->NowUs();
        solution = loop.Tick(in);
        saw_armed = loop.Mission().Id() == app::MissionStateId::kArmed;
    }
    Require(saw_armed, "scenario never armed");

    const auto& s = loop.LastSight();
    Require(s.target_valid, "sight target_valid false while armed");
    Require(s.impact_valid, "sight impact_valid false while armed");
    Require(s.wind_valid, "sight wind_valid false while armed");
    Require(s.height_valid, "sight height_valid false while armed");
    RequireNear(s.height_above_target_m, scenario_cfg.start_altitude_m, 1.0,
                "sight height vs release height");
    Require(!s.banner.empty(), "sight banner empty");
    Require(!s.payload_name.empty(), "sight payload name empty");
}
// ---- sight_feed.h -----------------------------------------------------------

TEST_CASE("SightFeed: Latest returns the last Publish") {
    droppoint::sight::SightFeed feed;
    SightState s;
    s.impact_valid = true;
    s.miss_now_m = 12.5;
    s.banner = "first";
    feed.Publish(s);
    s.miss_now_m = 3.25;
    s.banner = "second";
    feed.Publish(s);
    const auto got = feed.Latest();
    RequireNear(got.miss_now_m, 3.25, 1e-9, "feed miss_now_m");
    Require(got.banner == "second", "feed banner");
    Require(got.impact_valid, "feed impact_valid");
}

TEST_CASE("SightFeed: concurrent publish/read does not tear") {
    droppoint::sight::SightFeed feed;
    SightState s;
    std::atomic<int> reads{0};
    std::thread writer([&] {
        for (int i = 0; i < 2000; ++i) {
            s.miss_now_m = static_cast<double>(i);
            s.time_to_release_s = static_cast<double>(i);
            feed.Publish(s);
        }
    });
    std::thread reader([&] {
        for (int i = 0; i < 2000; ++i) {
            const auto g = feed.Latest();
            // both fields come from the same Publish — a torn copy would
            // show mismatched values
            RequireNear(g.miss_now_m, g.time_to_release_s, 1e-9,
                        "torn SightState read");
            ++reads;
        }
    });
    writer.join();
    reader.join();
    Require(reads.load() == 2000, "reader count");
}
}  // namespace
