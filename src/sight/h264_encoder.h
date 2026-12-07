// sight/h264_encoder.h
//
// I420 -> H.264 Annex-B encoder for the DJI-H264 payload-camera stream.
// Thin wrapper over Cisco openh264 (built statically); the implementation
// hides the codec headers so nothing downstream depends on them.
// Only compiled when DROPPOINT_SIGHT_VIDEO is on.
#pragma once

#include <cstdint>
#include <vector>

#include "frame.h"

namespace droppoint::sight {

struct H264Config {
    int width = 1280;
    int height = 720;
    int fps = 10;
    int bitrate_kbps = 1500;
};

class H264Encoder {
public:
    // Throws std::runtime_error on an unusable configuration or codec init
    // failure.
    explicit H264Encoder(const H264Config& cfg);
    ~H264Encoder();
    H264Encoder(const H264Encoder&) = delete;
    H264Encoder& operator=(const H264Encoder&) = delete;

    // One I420 frame in -> one Annex-B access unit out. Key frames start
    // with SPS+PPS+IDR (GOP "Period I"), others are one P slice. Never
    // returns an empty vector; contains no AUD (the caller appends it).
    std::vector<std::uint8_t> Encode(const Frame& frame, bool* is_idr);

    // Next Encode produces an IDR (with SPS/PPS).
    void ForceIdr();

private:
    struct Impl;
    Impl* impl_;
};

}  // namespace droppoint::sight
