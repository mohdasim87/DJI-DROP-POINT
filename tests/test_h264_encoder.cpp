// tests/test_h264_encoder.cpp
//
// The openh264-backed DJI-H264 encoder: GOP Period I layout (SPS+PPS+IDR
// every fps frames, P slices otherwise), SPS inside DJI limits, access-unit
// sizes, and aggregate bitrate. Built only with DROPPOINT_SIGHT_VIDEO.
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "test_framework.h"

#include "sight/dji_stream.h"
#include "sight/h264_encoder.h"
#include "sight/sight_renderer.h"

namespace {

using droppoint::sight::H264Config;
using droppoint::sight::H264Encoder;
using droppoint::sight::ParseSps;
using droppoint::sight::ScanNals;
using droppoint::sight::SightRenderer;
using droppoint::sight::SightState;

void Require(bool cond, const char* what) {
    if (!cond) throw droppoint::test::Failure(what);
}

SightState MovingState(int tick) {
    SightState s;
    s.aircraft_valid = true;
    s.aircraft = {0.0, 0.0, 58.0};
    s.aircraft_yaw_rad = 1.5708;
    s.ground_speed_mps = 1.0 + 0.2 * tick;
    s.target_valid = true;
    s.target_confirmed = true;
    s.target = {0.0, 30.0 - 0.5 * tick, 0.0};
    s.target_radius_m = 3.0;
    s.impact_valid = true;
    s.impact_if_released_now = {0.0, 2.0 - 0.3 * tick, 0.0};
    s.miss_now_m = std::fabs(s.target.n - s.impact_if_released_now.n);
    s.on_target_now = s.miss_now_m <= 3.0;
    s.predicted_miss_m = 0.5;
    s.p50_m = 0.2;
    s.p90_m = 0.7;
    s.fall_time_s = 3.8;
    s.height_valid = true;
    s.height_above_target_m = 58.0;
    s.wind_valid = true;
    s.wind_speed_mps = 5.0;
    s.wind_from_bearing_rad = 4.71;
    s.mission_state = 3;
    s.banner = ">> MANUAL T-10.0s";
    s.payload_name = "medical_pack_2kg";
    return s;
}

TEST_CASE("H264Encoder: GOP structure, SPS limits, and bitrate are within DJI-H264") {
    H264Encoder enc(H264Config{});
    SightRenderer renderer;
    droppoint::sight::Frame frame;
    std::size_t total = 0;

    for (int tick = 0; tick < 30; ++tick) {
        const SightState s = MovingState(tick);
        renderer.Render(s, &frame);
        bool is_idr = false;
        const auto au = enc.Encode(frame, &is_idr);
        Require(!au.empty(), "empty access unit");
        const auto nals = ScanNals(au.data(), au.size());
        Require(au.size() + 6 < 256 * 1024, "access unit + AUD over 256 KB");
        total += au.size() + 6;

        const bool expect_idr = tick % 10 == 0;
        Require(is_idr == expect_idr, "IDR cadence wrong");
        if (expect_idr) {
            Require(nals.size() == 3, "IDR AU must be SPS+PPS+IDR");
            Require(nals[0].type == 7 && nals[1].type == 8 && nals[2].type == 5,
                    "IDR AU not SPS,PPS,IDR");
            const auto sps =
                ParseSps(au.data() + nals[0].offset, nals[0].size);
            Require(sps.ok, "SPS did not parse");
            Require(sps.profile_idc == 66, "profile not Baseline");
            Require(sps.level_idc <= 50, "level above 5.0");
            Require(sps.max_num_ref_frames == 1, "refs != 1");
            Require(sps.frame_mbs_only, "not frame-only");
            Require(sps.chroma_format_idc == 1, "not 4:2:0");
            Require(sps.width == 1280 && sps.height == 720, "SPS dims wrong");
        } else {
            Require(nals.size() == 1 && nals[0].type == 1, "P frame must be one slice NAL");
        }
        for (const auto& n : nals) {
            Require(n.type != 9, "encoder emitted an AUD NAL");
        }
    }

    // 3.0 s of stream well under the 8 Mbit/s cap.
    Require(total * 8.0 / 3.0 < 8000000.0, "stream bitrate over 8 Mbit/s");
}

TEST_CASE("H264Encoder: 960x540 works, bad configs throw") {
    H264Config c;
    c.width = 960;
    c.height = 540;
    H264Encoder enc(c);
    SightRenderer renderer(droppoint::sight::SightOptions{960, 540});
    droppoint::sight::Frame frame;
    renderer.Render(MovingState(0), &frame);
    bool idr = false;
    const auto au = enc.Encode(frame, &idr);
    Require(idr && !au.empty(), "960x540 first frame not IDR");
    const auto nals = ScanNals(au.data(), au.size());
    const auto sps = ParseSps(au.data() + nals[0].offset, nals[0].size);
    Require(sps.ok && sps.width == 960 && sps.height == 540, "960x540 SPS wrong");

    H264Config bad = c;
    bad.width = 640;
    bad.height = 360;
    bool threw = false;
    try {
        H264Encoder e2(bad);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    Require(threw, "640x360 did not throw");

    bad = c;
    bad.width = 961;
    threw = false;
    try {
        H264Encoder e3(bad);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    Require(threw, "odd width did not throw");
}

}  // namespace
