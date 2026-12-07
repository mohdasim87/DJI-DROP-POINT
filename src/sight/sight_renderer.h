// sight/sight_renderer.h
//
// Renders the DropPoint "sight" picture: a top-down, heading-up bombsight
// map with the continuously computed impact point, plus a data panel, into
// an I420 frame. Pure software — no DJI or OS dependencies.
#pragma once

#include "frame.h"
#include "sight_state.h"

namespace droppoint::sight {

struct SightOptions {
    int width = 1280;
    int height = 720;
};

// Where the last Render placed things — exposed for tests and for any later
// overlay stage that needs the same projection.
struct SightLayout {
    double range_m = 50.0;      // map radius in metres (quantised step)
    double m_per_px = 0.0;      // metres per pixel inside the map square
    int map_cx = 0;             // map centre, pixels
    int map_cy = 0;
    int map_radius_px = 0;      // outer ring radius, pixels
    bool target_drawn = false;
    bool impact_drawn = false;
    int target_px = 0, target_py = 0;    // screen position actually drawn
    int impact_px = 0, impact_py = 0;    //   (clamped to the ring if outside)
};

class SightRenderer {
public:
    explicit SightRenderer(SightOptions opts = {});

    const SightLayout& Render(const SightState& state, Frame* out);

    // ENU offset (de, dn) relative to the aircraft -> screen pixel, using
    // the heading-up rotation and scale captured in `layout`.
    static void WorldToMap(const SightState& state, const SightLayout& layout, double e, double n,
                           int* px, int* py);

private:
    SightOptions opts_;
    SightLayout layout_;
    double range_m_ = 50.0;  // current quantised range (hysteresis state)
};

}  // namespace droppoint::sight
