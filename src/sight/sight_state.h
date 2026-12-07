// sight/sight_state.h
//
// Everything the sight renderer needs for one frame, filled by the guidance
// loop every tick. All SI units; positions in the project ENU frame
// (core/solution.h). Yaw uses the ENU math convention: 0 = East,
// counter-clockwise positive.
#pragma once

#include <string>

#include "core/solution.h"

namespace droppoint::sight {

struct SightState {
    // Aircraft
    bool aircraft_valid = false;
    core::EnuPoint aircraft{};
    double aircraft_yaw_rad = 0.0;  // ENU math angle, 0 = East, CCW+
    double ground_speed_mps = 0.0;

    // Target
    bool target_valid = false;
    bool target_confirmed = false;
    core::EnuPoint target{};
    double target_radius_m = 0.0;  // acceptable miss radius (payload spec)

    // Impact prediction
    bool impact_valid = false;
    core::EnuPoint impact_if_released_now{};
    double predicted_miss_m = 0.0;  // miss at the computed future release point (run-in)
    double miss_now_m = 0.0;        // impact_if_released_now vs target; valid with impact_valid
    bool on_target_now = false;     // impact_valid && miss_now_m <= target_radius_m
    double p50_m = 0.0;
    double p90_m = 0.0;
    double fall_time_s = 0.0;

    // Release / steering
    bool release_window_open = false;  // run-in release corridor — NOT a colour cue
    bool hover_mode = false;
    double time_to_release_s = 0.0;
    double steer_distance_m = 0.0;
    double steer_bearing_rad = 0.0;  // compass, 0 = North, CW+

    // Ground track (compass bearing of the horizontal velocity; valid at
    // ground speed >= 0.5 m/s)
    bool track_valid = false;
    double track_bearing_rad = 0.0;

    // Wind (from_bearing: compass direction the wind comes FROM)
    bool wind_valid = false;
    double wind_speed_mps = 0.0;
    double wind_from_bearing_rad = 0.0;
    double gust_sigma_mps = 0.0;

    // Height above the target's ground elevation
    bool height_valid = false;
    double height_above_target_m = 0.0;

    // Mission / UI
    int mission_state = 0;        // cast of app::MissionStateId
    bool auto_mode = false;
    bool hard_hold = false;
    std::string banner;           // first line of the floating-window text
    std::string caution;          // the "!!" soft-gate line, may be empty
    std::string payload_name;
};

}  // namespace droppoint::sight
