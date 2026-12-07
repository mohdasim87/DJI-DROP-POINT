// sight/sight_feed.h
//
// The latest SightState, handed from the guidance loop (which fills it on
// every tick) to the video-feed thread (which renders it at fps). A plain
// mutex-protected slot — a stale picture is fine, a torn one is not.
// DJI-free like the rest of sight/.
#pragma once

#include <mutex>

#include "sight_state.h"

namespace droppoint::sight {

class SightFeed {
public:
    void Publish(const SightState& s) {
        std::lock_guard<std::mutex> lock(mu_);
        latest_ = s;
    }

    SightState Latest() const {
        std::lock_guard<std::mutex> lock(mu_);
        return latest_;
    }

private:
    mutable std::mutex mu_;
    SightState latest_;
};

}  // namespace droppoint::sight
