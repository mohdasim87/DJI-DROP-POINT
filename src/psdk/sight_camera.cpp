// psdk/sight_camera.cpp — see header. Status: unverified — requires hardware.
//
// The PSDK camera handlers are plain C function pointers (no userdata), so
// the mutable camera state lives in the file-static block below — there is
// exactly one SightCamera per process, same as DJI's own camera-emu sample.
// Callbacks run on DJI's root thread: they must not block — the state mutex
// is held for copies only.
#include "sight_camera.h"

#include <dji_high_speed_data_channel.h>
#include <dji_payload_camera.h>

#include <chrono>
#include <cstring>
#include <exception>
#include <mutex>

#include "sight/dji_stream.h"
#include "sight/frame.h"
#include "sight/h264_encoder.h"
#include "sight/sight_renderer.h"
#include "util/logging.h"

namespace droppoint::psdk {

namespace {

// ---- camera state the common handlers serve --------------------------------

struct CameraState {
    E_DjiCameraMode mode = DJI_CAMERA_MODE_SHOOT_PHOTO;
    E_DjiCameraShootPhotoMode photo_mode = DJI_CAMERA_SHOOT_PHOTO_MODE_SINGLE;
    E_DjiCameraBurstCount burst_count = DJI_CAMERA_BURST_COUNT_2;
    T_DjiCameraPhotoTimeIntervalSettings interval{};
};

std::mutex g_camera_mu;
CameraState g_camera{};

T_DjiReturnCode GetSystemState(T_DjiCameraSystemState* state) {
    std::lock_guard<std::mutex> lock(g_camera_mu);
    // An idle camera in SHOOT_PHOTO mode: not shooting, not recording, no
    // error — the sight "records" nothing, it just streams.
    *state = T_DjiCameraSystemState{};
    state->cameraMode = g_camera.mode;
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

T_DjiReturnCode SetMode(E_DjiCameraMode mode) {
    std::lock_guard<std::mutex> lock(g_camera_mu);
    g_camera.mode = mode;
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

T_DjiReturnCode GetMode(E_DjiCameraMode* mode) {
    std::lock_guard<std::mutex> lock(g_camera_mu);
    *mode = g_camera.mode;
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

T_DjiReturnCode NotSupported() {
    return DJI_ERROR_SYSTEM_MODULE_CODE_NONSUPPORT;
}

T_DjiReturnCode SetShootPhotoMode(E_DjiCameraShootPhotoMode mode) {
    std::lock_guard<std::mutex> lock(g_camera_mu);
    g_camera.photo_mode = mode;
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

T_DjiReturnCode GetShootPhotoMode(E_DjiCameraShootPhotoMode* mode) {
    std::lock_guard<std::mutex> lock(g_camera_mu);
    *mode = g_camera.photo_mode;
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

T_DjiReturnCode SetPhotoBurstCount(E_DjiCameraBurstCount count) {
    std::lock_guard<std::mutex> lock(g_camera_mu);
    g_camera.burst_count = count;
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

T_DjiReturnCode GetPhotoBurstCount(E_DjiCameraBurstCount* count) {
    std::lock_guard<std::mutex> lock(g_camera_mu);
    *count = g_camera.burst_count;
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

T_DjiReturnCode SetPhotoTimeIntervalSettings(T_DjiCameraPhotoTimeIntervalSettings s) {
    std::lock_guard<std::mutex> lock(g_camera_mu);
    g_camera.interval = s;
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

T_DjiReturnCode GetPhotoTimeIntervalSettings(T_DjiCameraPhotoTimeIntervalSettings* s) {
    std::lock_guard<std::mutex> lock(g_camera_mu);
    *s = g_camera.interval;
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

T_DjiReturnCode GetSDCardState(T_DjiCameraSDCardState* state) {
    // A UI pacifier, mirroring the DJI sample's nominal card state so
    // Pilot 2 does not nag about a card — the sight records nothing.
    *state = T_DjiCameraSDCardState{};
    state->isInserted = true;
    state->isVerified = true;
    state->totalSpaceInMB = 1024;
    state->remainSpaceInMB = 1024;
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

std::string DjiErr(const char* what, T_DjiReturnCode code) {
    return std::string(what) + " failed (DJI error 0x" +
           std::to_string(static_cast<unsigned long long>(code)) + ")";
}

}  // namespace

SightCamera::SightCamera(const util::config::SightConfig& cfg, sight::SightFeed& feed)
    : cfg_(cfg), feed_(feed) {}

SightCamera::~SightCamera() { Stop(); }

bool SightCamera::Register(std::string* error) {
    T_DjiReturnCode code = DjiPayloadCamera_Init();
    if (code != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        if (error) *error = DjiErr("DjiPayloadCamera_Init", code);
        return false;
    }

    T_DjiCameraCommonHandler handler{};
    handler.GetSystemState = GetSystemState;
    handler.SetMode = SetMode;
    handler.GetMode = GetMode;
    handler.StartRecordVideo = [](void) { return NotSupported(); };
    handler.StopRecordVideo = [](void) { return NotSupported(); };
    handler.StartShootPhoto = [](void) { return NotSupported(); };
    handler.StopShootPhoto = [](void) { return NotSupported(); };
    handler.SetShootPhotoMode = SetShootPhotoMode;
    handler.GetShootPhotoMode = GetShootPhotoMode;
    handler.SetPhotoBurstCount = SetPhotoBurstCount;
    handler.GetPhotoBurstCount = GetPhotoBurstCount;
    handler.SetPhotoTimeIntervalSettings = SetPhotoTimeIntervalSettings;
    handler.GetPhotoTimeIntervalSettings = GetPhotoTimeIntervalSettings;
    handler.GetSDCardState = GetSDCardState;
    handler.FormatSDCard = [](void) { return NotSupported(); };
    code = DjiPayloadCamera_RegCommonHandler(&handler);
    if (code != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        if (error) *error = DjiErr("DjiPayloadCamera_RegCommonHandler", code);
        return false;
    }

    code = DjiPayloadCamera_SetVideoStreamType(DJI_CAMERA_VIDEO_STREAM_TYPE_H264_DJI_FORMAT);
    if (code != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        if (error) *error = DjiErr("DjiPayloadCamera_SetVideoStreamType", code);
        return false;
    }

    // The DJI sample's split: 10% data stream, 60% video, 30% download.
    T_DjiDataChannelBandwidthProportionOfHighspeedChannel proportion{};
    proportion.dataStream = 10;
    proportion.videoStream = 60;
    proportion.downloadStream = 30;
    code = DjiHighSpeedDataChannel_SetBandwidthProportion(proportion);
    if (code != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        if (error) *error = DjiErr("DjiHighSpeedDataChannel_SetBandwidthProportion", code);
        return false;
    }

    registered_ = true;
    return true;
}

void SightCamera::Start() {
    if (!registered_ || running_) return;
    running_ = true;
    const util::config::SightConfig cfg = cfg_;
    sight::SightFeed& feed = feed_;
    thread_ = std::thread([cfg, &feed, this]() {
      // Nothing thrown here may take the process down: the picture is an
      // aid, the guidance loop and the release path must keep running.
      try {
        sight::SightRenderer renderer(
            sight::SightOptions{cfg.width, cfg.height});
        sight::H264Encoder encoder(
            sight::H264Config{cfg.width, cfg.height, cfg.fps, cfg.bitrate_kbps});
        const auto period = std::chrono::milliseconds(1000 / cfg.fps);
        auto next = std::chrono::steady_clock::now();
        auto last_send_error = std::chrono::steady_clock::now() - std::chrono::seconds(10);
        while (running_) {
            next += period;
            const sight::SightState state = feed.Latest();
            sight::Frame frame = sight::MakeFrame(cfg.width, cfg.height);
            renderer.Render(state, &frame);
            const std::vector<std::uint8_t> au =
                sight::WithAud(encoder.Encode(frame, nullptr));
            for (const auto& [off, len] : sight::Chunks(au.size())) {
                const T_DjiReturnCode code =
                    DjiPayloadCamera_SendVideoStream(au.data() + off,
                                                     static_cast<std::uint32_t>(len));
                if (code != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
                    const auto now = std::chrono::steady_clock::now();
                    if (now - last_send_error >= std::chrono::seconds(5)) {
                        last_send_error = now;
                        DP_LOG_WARN("sight_camera",
                                    "DjiPayloadCamera_SendVideoStream failed (DJI error 0x" +
                                        std::to_string(static_cast<unsigned long long>(code)) +
                                        ") — continuing");
                    }
                }
            }
            // A cycle that overruns skips ahead rather than bursting.
            const auto now = std::chrono::steady_clock::now();
            if (next < now) next = now;
            std::this_thread::sleep_until(next);
        }
      } catch (const std::exception& e) {
        DP_LOG_ERROR("sight_camera", std::string("sight video stopped: ") + e.what());
        running_ = false;
      }
    });
}

void SightCamera::Stop() {
    running_ = false;
    if (thread_.joinable()) thread_.join();
}

}  // namespace droppoint::psdk
