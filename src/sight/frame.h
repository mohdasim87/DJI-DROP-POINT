// sight/frame.h
//
// An I420 (planar YUV 4:2:0) video frame: one full-resolution luma plane and
// two half-resolution chroma planes. Width and height must be even. The
// sight renderer draws into this so a later stage can feed the planes
// straight into an H.264 encoder without a format conversion.
#pragma once

#include <cstdint>
#include <vector>

namespace droppoint::sight {

struct Frame {
    int width = 0;   // pixels, even
    int height = 0;  // pixels, even
    std::vector<std::uint8_t> y;  // width * height
    std::vector<std::uint8_t> u;  // (width/2) * (height/2)
    std::vector<std::uint8_t> v;  // (width/2) * (height/2)
};

inline Frame MakeFrame(int width, int height) {
    Frame f;
    f.width = width;
    f.height = height;
    f.y.assign(static_cast<std::size_t>(width) * height, 0);
    const std::size_t chroma = static_cast<std::size_t>(width / 2) * (height / 2);
    f.u.assign(chroma, 128);
    f.v.assign(chroma, 128);
    return f;
}

struct Color {
    std::uint8_t y = 0;
    std::uint8_t u = 128;
    std::uint8_t v = 128;
};

// BT.601 full-range (JPEG) conversion.
inline Color FromRgb(int r, int g, int b) {
    const double y = 0.299 * r + 0.587 * g + 0.114 * b;
    const double u = 128.0 - 0.168736 * r - 0.331264 * g + 0.5 * b;
    const double v = 128.0 + 0.5 * r - 0.418688 * g - 0.081312 * b;
    const auto clamp = [](double x) {
        return static_cast<std::uint8_t>(x < 0.0 ? 0 : x > 255.0 ? 255 : x + 0.5);
    };
    return Color{clamp(y), clamp(u), clamp(v)};
}

}  // namespace droppoint::sight
