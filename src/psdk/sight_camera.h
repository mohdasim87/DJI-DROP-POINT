// psdk/sight_camera.h
//
// The sight picture as a PSDK payload camera: registers a minimal camera
// (all 15 common-handler callbacks — DJI requires the complete set) whose
// "video stream" is the sight renderer encoded as DJI-H264 and pushed with
// DjiPayloadCamera_SendVideoStream. Register() runs before
// DjiCore_ApplicationStart; Start() spawns the render/encode/send thread
// after it. A registration failure is a soft one — the caller logs it and
// the app continues without the picture.
//
// Linux/PSDK only — nothing here is compiled off that target.
#pragma once

#include <atomic>
#include <string>
#include <thread>

#include "sight/sight_feed.h"
#include "util/config.h"

namespace droppoint::psdk {

class SightCamera {
public:
    SightCamera(const util::config::SightConfig& cfg, sight::SightFeed& feed);
    ~SightCamera();  // Stop()

    SightCamera(const SightCamera&) = delete;
    SightCamera& operator=(const SightCamera&) = delete;

    // DjiPayloadCamera_Init + RegCommonHandler + SetVideoStreamType +
    // bandwidth split. False with a reason on any failure.
    bool Register(std::string* error);
    void Start();
    void Stop();
    bool running() const { return running_; }
    bool registered() const { return registered_; }

private:
    util::config::SightConfig cfg_;
    sight::SightFeed& feed_;
    std::atomic<bool> running_{false};
    std::atomic<bool> registered_{false};
    std::thread thread_;
};

}  // namespace droppoint::psdk
