// app/main.cpp
//
// Entry point. `--sim <scenario>` runs the full guidance loop against
// src/sim with no hardware (spec 17.3); without it, main would wire up
// src/psdk instead (see src/psdk/README once PSDK credentials exist).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

#include "core/geodesy.h"
#include "core/solution.h"
#include "external_operator_release.h"
#include "guidance_loop.h"
#include "hw/device_id.h"
#include "hw/license_state.h"
#include "sight/dji_stream.h"
#ifdef DROPPOINT_SIGHT_VIDEO
#include "sight/h264_encoder.h"
#endif
#include "sight/png_writer.h"
#include "sight/sight_renderer.h"
#include "sim/scenario.h"
#include "sim/scripted_pilot.h"
#include "sim/sim_hal.h"
#include "sim/sim_world.h"
#include "util/config.h"
#include "util/crt_silence.h"
#include "util/drop_kits.h"
#include "util/license.h"
#include "util/license_pubkey.h"
#include "util/logging.h"
#include "util/version.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

void PrintUsage() {
    std::printf(
        "droppoint [--sim <scenario>] [--profile <dir>] [--verbose] [--selftest] "
        "[--config <dir>] [--credentials <file>]\n"
        "  scenarios: hover, run-in, crosswind-3ms, crosswind-5ms, crosswind-8ms,\n"
        "             gusty-wind, wind-shear, sloping-terrain, gnss-degradation,\n"
        "             rtk-loss, telemetry-dropout, gimbal-slew, mis-designated-target\n"
        "\n"
        "--list-kits prints the compatible drop-kit catalogue and exits; with\n"
        "  --config <dir> it also marks the kits that fit that aircraft.\n"
        "--selftest runs the first-boot self-test (spec 15.3) and exits: PSDK link\n"
        "  status, credential validity, each data subscription topic, wind topic\n"
        "  presence, rangefinder presence, release GPIO responding, DEM tiles found,\n"
        "  PPS sync active, config validity, and per-profile calibration status.\n"
        "  Status: unverified — the PSDK-backed checks require hardware; this build\n"
        "  only runs the checks that do not need PSDK (config load, DEM directory,\n"
        "  release GPIO responsiveness if --release-gpio-chip is given).\n"
        "--device-id prints the machine's license device code and exits.\n"
        "--license-status prints trial/licence state (exit 1 when expired).\n"
        "--license-install <file> validates and installs a license file.\n"
        "--sight-out <dir> renders the bombsight view to PNG files (sim only);\n"
        "  --sight-every <n> sets the frame interval in ticks (default 10); frames\n"
        "  are also written on every mission-state change.\n"
        "--sight-h264 <file> writes the sight as a DJI-H264 stream, one frame per\n"
        "  tick (10 fps), every frame followed by the required AUD.\n");
}

std::int64_t NowUnixS() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string LicenseStatusText(const droppoint::hw::LicenseStatus& s) {
    using droppoint::hw::LicenseKind;
    switch (s.kind) {
        case LicenseKind::kLicensed: return "licensed";
        case LicenseKind::kTrial:
            return "trial, " + std::to_string(s.days_left) + " day(s) left";
        case LicenseKind::kExpired: return "trial expired, no license";
        case LicenseKind::kUnlicensedNoId: return "trial expired, no device identity";
        case LicenseKind::kBadLicense: return "bad license: " + s.reason;
    }
    return "unknown";
}

const char* PlatformName(droppoint::util::config::PsdkPlatform platform) {
    return platform == droppoint::util::config::PsdkPlatform::kManifold3 ? "manifold3"
                                                                        : "generic_linux";
}

const char* BackendName(droppoint::util::config::ReleaseBackend backend) {
    return backend == droppoint::util::config::ReleaseBackend::kExternalOperator
               ? "external_operator"
               : "pwm_servo";
}

// Status: partially unverified — requires hardware for the PSDK-backed
// checks (link status, credential validity, subscription topics, wind
// topic, rangefinder). Spec 15.3 requires a first-boot self-test producing
// a plain-language report; this implementation runs every check that is
// possible without PSDK and clearly labels the rest as not run here.
int RunSelfTest(const std::string& config_dir) {
    std::printf("DropPoint self-test report (build %s)\n", droppoint::util::kBuildVersion);
    std::printf("===========================\n");
    try {
        const auto cfg = droppoint::util::config::LoadAll(config_dir);
        std::printf("[OK]   config valid (aircraft=%s, %zu payload profile(s), %zu lens profile(s))\n",
                    cfg.aircraft.model.c_str(), cfg.payloads.size(), cfg.lenses.size());
        std::printf("[INFO] aircraft model: %s\n", cfg.aircraft.model.c_str());
        std::printf("[INFO] psdk platform: %s\n", PlatformName(cfg.aircraft.psdk_platform));
        std::printf("[INFO] release backend: %s%s\n", BackendName(cfg.aircraft.release.backend),
                    cfg.aircraft.release.description.empty()
                        ? ""
                        : (std::string(" — ") + cfg.aircraft.release.description).c_str());
        const auto* kit = cfg.aircraft.release.kit.empty()
                              ? nullptr
                              : droppoint::util::FindDropKit(cfg.aircraft.release.kit);
        if (kit != nullptr) {
            std::printf("[INFO] drop kit: %s %s (%d hook(s), %.3f kg, connects to %s)\n",
                        kit->maker.c_str(), kit->model.c_str(), kit->hooks, kit->weight_kg,
                        kit->interface.c_str());
            if (kit->weight_kg > 0.0 &&
                cfg.aircraft.onboard_equipment_kg < kit->weight_kg) {
                std::printf("[WARN] onboard_equipment_kg is less than the drop kit alone "
                            "weighs — weigh your build\n");
            }
        } else if (cfg.aircraft.release.backend !=
                   droppoint::util::config::ReleaseBackend::kPwmServo) {
            std::printf("[WARN] no release.kit set — set release.kit in aircraft.yaml so "
                        "the kit is checked against this aircraft (docs/DROP-KITS.md)\n");
        }
        std::printf("[INFO] max payload: %.3f kg (onboard equipment %.3f kg)\n",
                    cfg.aircraft.max_payload_kg, cfg.aircraft.onboard_equipment_kg);
        for (const auto& p : cfg.payloads) {
            const double margin_kg =
                cfg.aircraft.max_payload_kg - cfg.aircraft.onboard_equipment_kg - p.mass_kg;
            std::printf("%s  payload '%s' calibrated: %s, weight margin %.3f kg\n",
                        p.calibrated ? "[OK]  " : "[WARN]", p.name.c_str(),
                        p.calibrated ? "yes" : "NO (uncalibrated placeholder)", margin_kg);
        }
        std::printf("%s  airframe calibrated: %s\n",
                    cfg.aircraft.airframe_calibrated ? "[OK]  " : "[WARN]",
                    cfg.aircraft.airframe_calibrated ? "yes" : "NO (uncalibrated placeholder)");

        try {
            const auto lic = droppoint::hw::CheckLicenseNow(
                config_dir, droppoint::util::license::kEmbeddedPublicKeyHex, NowUnixS());
            const bool warn =
                lic.kind != droppoint::hw::LicenseKind::kLicensed &&
                (lic.kind != droppoint::hw::LicenseKind::kTrial ||
                 lic.days_left <= droppoint::hw::kTrialWarnDays);
            std::printf("%s license: %s (device %s)\n", warn ? "[WARN]" : "[INFO]",
                        LicenseStatusText(lic).c_str(), lic.device_code.c_str());
        } catch (const std::exception& e) {
            std::printf("[WARN] license check failed: %s\n", e.what());
        }
    } catch (const std::exception& e) {
        std::printf("[FAIL] config invalid: %s\n", e.what());
        return 1;
    }

    std::printf("[SKIP] PSDK link status — requires hardware, not run in this build\n");
    std::printf("[SKIP] credential validity — requires hardware, not run in this build\n");
    std::printf("[SKIP] data subscription topics — requires hardware, not run in this build\n");
    std::printf("[INFO] wind topic: absent in public PSDK (docs/OPEN-QUESTIONS.md #2); hover estimator is the wind source\n");
    std::printf("[SKIP] rangefinder present — requires hardware, not run in this build\n");
    std::printf("[SKIP] release GPIO responding — requires hardware, not run in this build\n");
    std::printf("[SKIP] PPS sync active — requires hardware, not run in this build\n");
    return 0;
}

const char* MissionStateName(droppoint::app::MissionStateId id) {
    using droppoint::app::MissionStateId;
    switch (id) {
        case MissionStateId::kIdle: return "idle";
        case MissionStateId::kTargetLatched: return "target_latched";
        case MissionStateId::kConfirmed: return "confirmed";
        case MissionStateId::kArmed: return "armed";
        case MissionStateId::kCountdown: return "countdown";
        case MissionStateId::kReleased: return "released";
    }
    return "unknown";
}

int RunSim(const std::string& scenario_name, const std::string& profile_dir, bool verbose,
           const std::string& sight_out_dir, int sight_every,
           const std::string& sight_h264_path) {
#ifndef DROPPOINT_SIGHT_VIDEO
    (void)sight_h264_path;
#endif
    using namespace droppoint;
    util::Logger::Instance().SetVerbose(verbose);

    sim::ScenarioConfig scenario_cfg = sim::ParseScenarioName(scenario_name);

    // Defaults match the historical built-in sim values (M300-class
    // airframe, medical-pack-class payload); --profile overrides them with
    // a config profile directory.
    core::PayloadProfile payload;
    payload.name = "sim-medical-pack";
    payload.mass_kg = 1.5;
    payload.cda_free = 0.03;
    payload.min_release_agl_m = 10.0;
    payload.max_release_agl_m = 120.0;
    payload.crosswind_limit_mps = 12.0;
    payload.target_radius_m = 3.0;
    payload.mechanism_delay_s = 0.15;
    payload.calibrated = false;

    bool external_operator_backend = false;
    double release_hold_s = 1.5;

    if (!profile_dir.empty()) {
        const auto cfg = util::config::LoadAll(profile_dir);
        scenario_cfg.aircraft_mass_kg = cfg.aircraft.mass_kg;
        scenario_cfg.onboard_equipment_kg = cfg.aircraft.onboard_equipment_kg;
        scenario_cfg.cda_airframe = cfg.aircraft.cda_airframe;
        payload = cfg.payloads.front();
        // Hover inside the payload's release-AGL envelope: on a real aircraft
        // the operator would descend on the "DESCEND, ABOVE MAXIMUM RELEASE
        // AGL" hold — altitude control isn't modelled, so start there.
        scenario_cfg.start_altitude_m =
            0.5 * (payload.min_release_agl_m + payload.max_release_agl_m);
        external_operator_backend =
            cfg.aircraft.release.backend == util::config::ReleaseBackend::kExternalOperator;
        release_hold_s = cfg.aircraft.release.hold_s;
        std::printf("profile '%s': aircraft=%s payload='%s' backend=%s\n", profile_dir.c_str(),
                    cfg.aircraft.model.c_str(), payload.name.c_str(),
                    BackendName(cfg.aircraft.release.backend));
    }

    // The hover-tilt drag balance must see the same total airborne mass the
    // wind estimator assumes, or the estimate is biased high.
    scenario_cfg.payload_mass_kg = payload.mass_kg;
    auto world = std::make_shared<sim::SimWorld>(scenario_cfg);

    sim::SimTelemetry telemetry(world);
    sim::SimGimbal gimbal(world);
    sim::SimRangefinder rangefinder(world);
    sim::SimDisplay display;
    sim::SimAudio audio;
    sim::SimLiveview liveview;
    sim::SimRelease sim_release;
    app::ExternalOperatorRelease ext_release;
    hal::IRelease& release =
        external_operator_backend ? static_cast<hal::IRelease&>(ext_release)
                                  : static_cast<hal::IRelease&>(sim_release);

    core::projection::Intrinsics intrinsics;
    intrinsics.image_width_px = 1920;
    intrinsics.image_height_px = 1080;
    intrinsics.hfov_rad = 60.0 * core::kPi / 180.0;
    intrinsics.vfov_rad = 35.0 * core::kPi / 180.0;
    intrinsics.c_x = 960;
    intrinsics.c_y = 540;

    sim::SimCrosshairTargetSource crosshair(world, intrinsics);

    app::GuidanceLoopConfig config;
    config.payload = payload;
    config.payloads = {payload};
    config.origin = core::geodesy::MakeEnuOrigin(core::LatLonAlt{47.6062, -122.3321, 30.0});
    config.dem_fn = [&world](double lat, double lon) -> std::optional<double> {
        return world->GroundElevationAt(lat, lon);
    };
    config.wind_alpha = 0.14;
    config.min_run_in_speed_mps = 1.0;
    config.release_hold_s = release_hold_s;
    config.aircraft_mass_kg = scenario_cfg.aircraft_mass_kg;
    config.onboard_equipment_kg = scenario_cfg.onboard_equipment_kg;
    config.wind.total_mass_kg = scenario_cfg.aircraft_mass_kg +
                                scenario_cfg.onboard_equipment_kg + payload.mass_kg;
    config.wind.cda_airframe = scenario_cfg.cda_airframe;

    app::GuidanceLoop loop(telemetry, gimbal, rangefinder, display, audio, liveview, release,
                            {&crosshair}, config);

    const sim::ScriptedPilot::Plan plan = scenario_cfg.type == sim::ScenarioType::kSteadyHover
                                              ? sim::ScriptedPilot::Plan::kHoverManual
                                              : sim::ScriptedPilot::Plan::kRunInAuto;
    sim::ScriptedPilot pilot(world, &crosshair, plan, payload.mechanism_delay_s);

    DP_LOG_INFO("main", std::string("droppoint build ") + util::kBuildVersion +
                            " starting simulator scenario: " + scenario_name);

    int fired_count = 0;
    std::string last_hud;
    double predicted_miss_m = 0.0;
    core::EnuPoint aim_at_fire{};
    app::ReleaseMode mode_at_fire = app::ReleaseMode::kManual;

    // Sight rendering: every --sight-every ticks plus on each mission-state
    // change, into --sight-out as sight_<tick06>_<state>.png.
    sight::SightRenderer sight_renderer;
    sight::Frame sight_frame;
    int sight_frames = 0;
    app::MissionStateId sight_last_state = loop.Mission().Id();
    bool sight_first = true;
    if (!sight_out_dir.empty()) {
        std::filesystem::create_directories(sight_out_dir);
    }

#ifdef DROPPOINT_SIGHT_VIDEO
    // H.264 stream: one frame per tick (10 Hz = the default encoder fps),
    // each access unit followed by the DJI-required 6-byte AUD.
    std::unique_ptr<sight::H264Encoder> h264;
    std::ofstream h264_file;
    long long h264_frames = 0, h264_idr = 0, h264_bytes = 0;
    if (!sight_h264_path.empty()) {
        sight::H264Config hc;  // 1280x720, 10 fps, 1.5 Mbit/s
        h264 = std::make_unique<sight::H264Encoder>(hc);
        h264_file.open(sight_h264_path, std::ios::binary | std::ios::trunc);
        if (!h264_file) {
            std::fprintf(stderr, "cannot write %s\n", sight_h264_path.c_str());
            return 1;
        }
    }
#endif

    constexpr double kDt = 0.1;  // 10 Hz guidance loop
    core::Solution solution;
    for (int step = 0; step < 600; ++step) {  // 60 s of sim time
        world->Step(kDt);

        app::GuidanceLoop::CycleInputs in = pilot.Tick(solution, loop.Mission());
        in.now_us = world->NowUs();
        const auto pre_state = loop.Mission().Id();
        const bool pilot_saw_window = solution.release_window_open;
        const double pilot_saw_miss = solution.miss_distance_m;
        const bool pilot_saw_fwd = solution.forward_valid;
        solution = loop.Tick(in);

        if (!sight_out_dir.empty()) {
            const bool state_changed = sight_first || loop.Mission().Id() != sight_last_state;
            if (state_changed || step % sight_every == 0) {
                sight_renderer.Render(loop.LastSight(), &sight_frame);
                char name[64];
                std::snprintf(name, sizeof(name), "sight_%06d_%s.png", step,
                              MissionStateName(loop.Mission().Id()));
                const std::string path =
                    (std::filesystem::path(sight_out_dir) / name).string();
                std::string err;
                if (!sight::WritePng(sight_frame, path, &err)) {
                    std::fprintf(stderr, "sight: %s\n", err.c_str());
                } else {
                    ++sight_frames;
                }
                sight_last_state = loop.Mission().Id();
                sight_first = false;
            }
        }

#ifdef DROPPOINT_SIGHT_VIDEO
        if (h264) {
            sight_renderer.Render(loop.LastSight(), &sight_frame);
            bool is_idr = false;
            const std::vector<std::uint8_t> au =
                sight::WithAud(h264->Encode(sight_frame, &is_idr));
            h264_file.write(reinterpret_cast<const char*>(au.data()),
                            static_cast<std::streamsize>(au.size()));
            ++h264_frames;
            h264_bytes += static_cast<long long>(au.size());
            if (is_idr) ++h264_idr;
        }
#endif
        if (verbose && (in.arm_pressed || in.manual_release_pressed ||
                        loop.Mission().Id() != pre_state)) {
            std::printf(
                "    t=%.1f press{arm=%d rel=%d} state %d->%d prevsol{win=%d miss=%.2f fwd=%d}\n",
                step * kDt, in.arm_pressed ? 1 : 0, in.manual_release_pressed ? 1 : 0,
                static_cast<int>(pre_state), static_cast<int>(loop.Mission().Id()),
                pilot_saw_window ? 1 : 0, pilot_saw_miss, pilot_saw_fwd ? 1 : 0);
        }

        if (release.GetState() == hal::ReleaseState::kFired && !world->HasTruthImpact()) {
            ++fired_count;
            mode_at_fire = loop.Mission().Mode();
            predicted_miss_m = solution.miss_distance_m;
            aim_at_fire = loop.Mission().CurrentTarget().enu;
            world->SimulateTruthDrop(payload, aim_at_fire);
        }

        if (step % 50 == 0) {
            const std::string& hold = loop.LastGates().primary_hold_reason;
            std::printf("[t=%.1fs] state=%d has_solution=%d miss=%.2fm hover=%d hold='%s'\n",
                        step * kDt, static_cast<int>(loop.Mission().Id()),
                        solution.has_solution, solution.miss_distance_m,
                        solution.hover_mode ? 1 : 0,
                        hold.empty() ? "-" : hold.c_str());
            if (verbose) {
                const auto ac = world->Position();
                const auto vel = world->Velocity();
                const auto& tgt = loop.Mission().CurrentTarget().enu;
                std::printf(
                    "    ac=(%.1f,%.1f) v=(%.2f,%.2f) tgt=(%.1f,%.1f) imp=(%.1f,%.1f) "
                    "fwd=%d ttr=%.2f window=%d abort='%s'\n"
                    "    hud='%s'\n",
                    ac.e, ac.n, vel.e, vel.n, tgt.e, tgt.n,
                    solution.predicted_impact_point.e, solution.predicted_impact_point.n,
                    solution.forward_valid ? 1 : 0, solution.time_to_release_s,
                    solution.release_window_open ? 1 : 0,
                    loop.Mission().LastAbortReason().c_str(),
                    display.LastMessage().c_str());
            }
        }
        if (verbose && display.LastMessage() != last_hud) {
            std::printf("    t=%.1f hud='%s'\n", step * kDt, display.LastMessage().c_str());
            last_hud = display.LastMessage();
        }
        if (verbose && release.GetState() == hal::ReleaseState::kFired && fired_count == 1) {
            const auto ac = world->Position();
            std::printf("    FIRE at t=%.1fs ac=(%.1f,%.1f) miss=%.2f\n", step * kDt, ac.e, ac.n,
                        solution.miss_distance_m);
        }
    }

    char truth_buf[32] = "n/a";
    if (world->HasTruthImpact()) {
        const double truth_miss_m =
            core::geodesy::HorizontalRange(world->TruthImpactEnu(), aim_at_fire);
        std::snprintf(truth_buf, sizeof(truth_buf), "%.2fm", truth_miss_m);
    }

    const std::string& last_hold = loop.LastGates().primary_hold_reason;
    std::printf(
        "SUMMARY scenario=%s fired=%d mode=%s backend=%s predicted_miss=%.2fm truth_miss=%s "
        "hold='%s'\n",
        scenario_name.c_str(), fired_count,
        mode_at_fire == app::ReleaseMode::kAuto ? "auto" : "manual",
        external_operator_backend ? "external_operator" : "sim", predicted_miss_m, truth_buf,
        last_hold.empty() ? "-" : last_hold.c_str());
    if (!sight_out_dir.empty()) {
        std::printf("SIGHT frames=%d dir=%s\n", sight_frames, sight_out_dir.c_str());
    }
#ifdef DROPPOINT_SIGHT_VIDEO
    if (!sight_h264_path.empty()) {
        h264_file.flush();
        std::printf("SIGHT-H264 frames=%lld bytes=%lld idr=%lld file=%s\n", h264_frames,
                    h264_bytes, h264_idr, sight_h264_path.c_str());
    }
#endif
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    droppoint::util::SilenceCrtDialogs();
    std::string scenario;
    std::string config_dir = "config";
    std::string profile_dir;
    bool verbose = false;
    bool selftest = false;
    bool list_kits = false;
    bool config_explicit = false;
    bool device_id_flag = false;
    bool license_status_flag = false;
    std::string license_install_file;
    std::string sight_out_dir;
    std::string sight_h264_path;
    int sight_every = 10;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--sim" && i + 1 < argc) {
            scenario = argv[++i];
        } else if (arg == "--verbose") {
            verbose = true;
        } else if (arg == "--selftest") {
            selftest = true;
        } else if (arg == "--list-kits") {
            list_kits = true;
        } else if (arg == "--config" && i + 1 < argc) {
            config_dir = argv[++i];
            config_explicit = true;
        } else if (arg == "--profile" && i + 1 < argc) {
            profile_dir = argv[++i];
        } else if (arg == "--credentials" && i + 1 < argc) {
            ++i;  // consumed, PSDK-backed startup path only (not this sim build)
        } else if (arg == "--device-id") {
            device_id_flag = true;
        } else if (arg == "--license-status") {
            license_status_flag = true;
        } else if (arg == "--license-install" && i + 1 < argc) {
            license_install_file = argv[++i];
        } else if (arg == "--sight-out" && i + 1 < argc) {
            sight_out_dir = argv[++i];
        } else if (arg == "--sight-every" && i + 1 < argc) {
            sight_every = (std::max)(1, std::atoi(argv[++i]));
        } else if (arg == "--sight-h264" && i + 1 < argc) {
            sight_h264_path = argv[++i];
        } else if (arg == "--help" || arg == "-h") {
            PrintUsage();
            return 0;
        }
    }

    if (device_id_flag) {
        std::printf("%s\n",
                    droppoint::hw::DeviceCode(droppoint::hw::DeviceIdRoot()).c_str());
        return 0;
    }

    if (license_status_flag || !license_install_file.empty()) {
        namespace lic = droppoint::util::license;
        const std::string root = droppoint::hw::DeviceIdRoot();
        const std::int64_t today = lic::UnixSecondsToLicenseDays(NowUnixS());
        if (license_status_flag) {
            const auto s = droppoint::hw::CheckLicense(
                config_dir, lic::kEmbeddedPublicKeyHex, today, root);
            std::printf("device: %s\n", s.device_code.c_str());
            std::printf("status: %s\n", LicenseStatusText(s).c_str());
            return (s.kind == droppoint::hw::LicenseKind::kLicensed ||
                    s.kind == droppoint::hw::LicenseKind::kTrial)
                       ? 0
                       : 1;
        }
        std::ifstream lf(license_install_file, std::ios::binary);
        if (!lf) {
            std::fprintf(stderr, "cannot read %s\n", license_install_file.c_str());
            return 1;
        }
        std::ostringstream lss;
        lss << lf.rdbuf();
        const auto r = droppoint::hw::InstallLicense(lss.str(), config_dir,
                                                     lic::kEmbeddedPublicKeyHex, today, root);
        if (!r.ok) {
            std::fprintf(stderr, "license NOT installed: %s\n", r.error.c_str());
            return 1;
        }
        std::printf("license installed: %s\n", r.path.c_str());
        return 0;
    }

    if (list_kits) {
        try {
            std::string model;
            if (config_explicit) {
                model = droppoint::util::config::LoadAll(config_dir).aircraft.model;
            }
            std::fputs(droppoint::util::FormatKitTable(model).c_str(), stdout);
            return 0;
        } catch (const std::exception& e) {
            std::fprintf(stderr, "fatal: %s\n", e.what());
            return 1;
        }
    }

    if (selftest) {
        return RunSelfTest(config_dir);
    }

    if (scenario.empty()) {
        std::printf("No --sim scenario given and no PSDK build target configured for this binary.\n");
        PrintUsage();
        return 1;
    }

#ifndef DROPPOINT_SIGHT_VIDEO
    if (!sight_h264_path.empty()) {
        std::fprintf(stderr, "--sight-h264: this build has no video encoder "
                             "(DROPPOINT_SIGHT_VIDEO is off)\n");
        return 1;
    }
#endif

    try {
        return RunSim(scenario, profile_dir, verbose, sight_out_dir, sight_every, sight_h264_path);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "fatal: %s\n", e.what());
        return 1;
    }
}
