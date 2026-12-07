// psdk/main_psdk.cpp
//
// Real aircraft entry point (Linux only). Status: unverified — requires
// hardware; the selftest/--no-link paths are what CI and the install test
// exercise.
//
// Usage:
//   droppoint [--config <dir>] [--credentials <file>] [--verbose]
//   droppoint --selftest [--no-link] [same path flags]
//   droppoint --probe-widgets <mount position> [same path flags]
//   droppoint --version
//
// Path resolution (a Manifold 3 app starts with NO arguments, cwd = the
// app directory):
//   config      --config | ./config | <exe>/../config | /opt/droppoint/config
//   credentials --credentials | <config>/credentials.yaml | /etc/droppoint/credentials.yaml
//   log dir     system.yaml log_directory, falling back to ./data/logs when unwritable
//   widgets     <config>/../assets/widget | /opt/droppoint/assets/widget

#include <dji_aircraft_info.h>
#include <dji_core.h>
#include <dji_typedef.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "app/crosshair_target_source.h"
#include "app/external_operator_release.h"
#include "app/guidance_loop.h"
#include "core/geodesy.h"
#include "core/solution.h"
#include "hal/i_release.h"
#include "hw/conversions.h"
#include "hw/file_ownership.h"
#include "hw/logging_audio.h"
#include "hw/null_liveview.h"
#include "hw/operator_inputs.h"
#include "hw/pwm_servo_release.h"
#include "hw/sd_notify.h"
#include "hw/terrain_provider.h"
#include "hw/widget_map.h"
#include "hw/widget_ui.h"
#include "psdk/app_registration.h"
#include "psdk/audio_hms.h"
#include "psdk/display_floating_window.h"
#include "psdk/gimbal_psdk.h"
#include "psdk/hal_uart.h"
#include "psdk/platform_linux.h"
#include "psdk/probe_widgets.h"
#include "psdk/rangefinder_camera_manager.h"
#include "psdk/release_widget.h"
#include "psdk/sight_camera.h"
#include "sight/sight_feed.h"
#include "hw/auth_chip.h"
#include "hw/device_id.h"
#include "hw/license_state.h"
#include "hw/selftest_report.h"
#include "psdk/telemetry_subscription.h"
#include "psdk/widget_bridge.h"
#include "util/config.h"
#include "util/license.h"
#include "util/license_pubkey.h"
#include "util/drop_kits.h"
#include "util/drop_log.h"
#include "util/logging.h"
#include "util/version.h"

namespace {

namespace fs = std::filesystem;
using droppoint::util::config::AircraftConfig;
using droppoint::util::config::Config;

std::atomic<bool> g_running{true};
droppoint::hal::IRelease* g_release_for_shutdown = nullptr;

void SignalHandler(int) { g_running = false; }

// Last-ditch safety: drive the release to safe no matter how we die.
void SafeShutdown() {
    droppoint::hw::SdNotifyStopping();
    if (g_release_for_shutdown != nullptr) {
        g_release_for_shutdown->SetSafe();
    }
}

void TerminateHandler() {
    SafeShutdown();
    std::fprintf(stderr, "droppoint: std::terminate — release driven safe\n");
    std::abort();
}

std::uint64_t NowUs() {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

void Usage() {
    std::printf(
        "droppoint %s (%s)\n"
        "  droppoint [--config <dir>] [--credentials <file>] [--verbose]\n"
        "  droppoint --selftest [--no-link] [path flags]\n"
        "  droppoint --check-auth-chip [path flags]  (reset + probe the\n"
        "                                     certified chip at 0x2A; no\n"
        "                                     aircraft link needed)\n"
        "  droppoint --probe-widgets <mount position> [path flags]\n"
        "  droppoint --list-kits [--config <dir>]  (with --config, marks the\n"
        "                                         kits that fit that aircraft)\n"
        "  droppoint --device-id             (prints the DJI-... code the\n"
        "                                   vendor binds your license to)\n"
        "  droppoint --license-status        (trial/licence state; exit 1\n"
        "                                   when expired or invalid)\n"
        "  droppoint --license-install <file>  (validate + install a .lic)\n"
        "  droppoint --version\n",
        droppoint::util::kVersionString, droppoint::util::kBuildVersion);
}

bool DirExists(const fs::path& p) { return std::filesystem::is_directory(p); }

// A config dir counts as found when aircraft.yaml is present.
std::string ResolveConfigDir(const std::string& explicit_dir, const fs::path& exe_dir) {
    std::vector<fs::path> candidates;
    if (!explicit_dir.empty()) candidates.emplace_back(explicit_dir);
    candidates.emplace_back("./config");
    candidates.emplace_back(exe_dir / ".." / "config");
    candidates.emplace_back("/opt/droppoint/config");
    for (const auto& c : candidates) {
        if (std::filesystem::exists(c / "aircraft.yaml")) {
            return c.lexically_normal().string();
        }
    }
    if (!explicit_dir.empty()) return explicit_dir;  // report it verbatim in the error
    throw std::runtime_error(
        "no config directory found (searched --config, ./config, <exe>/../config, "
        "/opt/droppoint/config)");
}

// Writes a probe file to test writability; returns true on success.
bool DirIsWritable(const fs::path& dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const fs::path probe = dir / ".write_test";
    FILE* f = std::fopen(probe.string().c_str(), "w");
    if (f == nullptr) return false;
    std::fclose(f);
    std::filesystem::remove(probe, ec);
    return true;
}

// A private per-process scratch directory (mkdtemp, mode 0700) for the
// generated widget files. Widget output is runtime state consumed by the
// PSDK widget-file registration — never shared install state, so a root
// selftest cannot leave files the service user cannot overwrite.
// Base order: $RUNTIME_DIRECTORY (systemd RuntimeDirectory=droppoint ->
// /run/droppoint, already owned by the service user), then $TMPDIR, then
// /tmp. Returns "" when no base is writable.
std::string MakePrivateScratchDir() {
    std::vector<std::string> bases;
    if (const char* r = std::getenv("RUNTIME_DIRECTORY"); r != nullptr && *r != '\0') {
        bases.emplace_back(r);
    }
    if (const char* t = std::getenv("TMPDIR"); t != nullptr && *t != '\0') {
        bases.emplace_back(t);
    }
    bases.emplace_back("/tmp");
    for (const std::string& base : bases) {
        std::string tmpl = base + "/droppoint-widget-XXXXXX";
        std::vector<char> buf(tmpl.begin(), tmpl.end());
        buf.push_back('\0');
        if (::mkdtemp(buf.data()) != nullptr) return buf.data();
    }
    return {};
}

// Removes the private scratch dir at scope exit, whichever way main leaves.
struct ScratchDirGuard {
    std::string path;
    ~ScratchDirGuard() {
        if (!path.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    }
};

// Saves the selftest report into the log directory. On failure the caller
// appends a WARN line so the report never silently loses itself; on success
// the file is adopted into the log directory's ownership.
bool SaveSelftestReport(const std::string& log_dir, const std::string& report,
                        std::string* out_path) {
    std::error_code ec;
    std::filesystem::create_directories(log_dir, ec);
    const std::string path = (fs::path(log_dir) / "selftest.txt").string();
    if (out_path != nullptr) *out_path = path;
    FILE* f = std::fopen(path.c_str(), "w");
    if (f == nullptr) return false;
    std::fputs(report.c_str(), f);
    std::fclose(f);
    droppoint::hw::AdoptOwnerFromDir(path, log_dir);
    return true;
}

std::string ReadBoardModel() {
    std::ifstream f("/sys/firmware/devicetree/base/model", std::ios::binary);
    if (!f) return {};
    std::ostringstream ss;
    ss << f.rdbuf();
    std::string clean;
    for (const char c : ss.str()) {
        if (c != '\0') clean.push_back(c);  // devicetree model is NUL-terminated
    }
    const auto first = clean.find_first_not_of(" \t\r\n");
    const auto last = clean.find_last_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    return clean.substr(first, last - first + 1);
}

T_DjiUserInfo MakeUserInfo(const droppoint::psdk::Credentials& creds) {
    T_DjiUserInfo info{};
    auto copy = [](char* dst, std::size_t cap, const std::string& src, const char* field) {
        if (src.size() >= cap) {
            throw std::runtime_error(std::string("credentials field '") + field +
                                     "' is longer than the PSDK struct allows");
        }
        std::memcpy(dst, src.c_str(), src.size());
    };
    copy(info.appName, sizeof(info.appName), creds.app_name, "app_name");
    copy(info.appId, sizeof(info.appId), creds.app_id, "app_id");
    copy(info.appKey, sizeof(info.appKey), creds.app_key, "app_key");
    copy(info.appLicense, sizeof(info.appLicense), creds.app_license, "app_license");
    copy(info.developerAccount, sizeof(info.developerAccount), creds.developer_account,
         "developer_account");
    copy(info.baudRate, sizeof(info.baudRate), creds.baud_rate, "baud_rate");
    return info;
}

// ---- licensing helpers -----------------------------------------------------

std::int64_t NowUnixS() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

bool LicenseAllowsArming(const droppoint::hw::LicenseStatus& s) {
    return s.kind == droppoint::hw::LicenseKind::kLicensed ||
           s.kind == droppoint::hw::LicenseKind::kTrial;
}

// Floating-window addendum: trial countdown in the last warn window, or a
// flag for any non-arming state (the hard gate carries the real hold).
std::string LicenseWindowLine(const droppoint::hw::LicenseStatus& s) {
    using droppoint::hw::LicenseKind;
    if (s.kind == LicenseKind::kTrial && s.days_left <= droppoint::hw::kTrialWarnDays) {
        return "LICENSE: " + std::to_string(s.days_left) + "D LEFT";
    }
    if (s.kind == LicenseKind::kBadLicense) {
        return "LICENSE INVALID - CONTACT VENDOR";
    }
    return "";
}

std::string LicenseStatusText(const droppoint::hw::LicenseStatus& s) {
    using droppoint::hw::LicenseKind;
    std::string t;
    switch (s.kind) {
        case LicenseKind::kLicensed:
            t = "licensed (bound to this device";
            if (!s.license_path.empty()) t += ", " + s.license_path;
            t += ")";
            break;
        case LicenseKind::kTrial:
            t = "trial, " + std::to_string(s.days_left) + " day(s) left";
            if (!s.trial_persistent) t += " [state not persistent]";
            break;
        case LicenseKind::kExpired: t = "trial expired, no license"; break;
        case LicenseKind::kUnlicensedNoId:
            t = "trial expired and no device identity";
            break;
        case LicenseKind::kBadLicense: t = "bad license: " + s.reason; break;
    }
    if (!s.reason.empty() && s.kind != LicenseKind::kBadLicense) {
        t += " (note: " + s.reason + ")";
    }
    return t;
}

void CheckDji(T_DjiReturnCode code, const char* what) {
    if (code != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        throw std::runtime_error(std::string(what) + " failed (DJI error 0x" +
                                 std::to_string(static_cast<unsigned long long>(code)) + ")");
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::string explicit_config;
    std::string explicit_credentials;
    bool selftest = false;
    bool no_link = false;
    bool verbose = false;
    bool list_kits = false;
    bool check_auth_chip = false;
    bool device_id_flag = false;
    bool license_status_flag = false;
    std::string license_install_file;
    int probe_position = -1;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--config" && i + 1 < argc) {
            explicit_config = argv[++i];
        } else if (arg == "--credentials" && i + 1 < argc) {
            explicit_credentials = argv[++i];
        } else if (arg == "--selftest") {
            selftest = true;
        } else if (arg == "--no-link") {
            no_link = true;
        } else if (arg == "--probe-widgets" && i + 1 < argc) {
            probe_position = std::atoi(argv[++i]);
        } else if (arg == "--verbose") {
            verbose = true;
        } else if (arg == "--list-kits") {
            list_kits = true;
        } else if (arg == "--check-auth-chip") {
            check_auth_chip = true;
        } else if (arg == "--device-id") {
            device_id_flag = true;
        } else if (arg == "--license-status") {
            license_status_flag = true;
        } else if (arg == "--license-install" && i + 1 < argc) {
            license_install_file = argv[++i];
        } else if (arg == "--version") {
            std::printf("droppoint %s (build %s)\n", droppoint::util::kVersionString,
                        droppoint::util::kBuildVersion);
            return 0;
        } else if (arg == "--help" || arg == "-h") {
            Usage();
            return 0;
        } else {
            std::fprintf(stderr, "unknown argument: %s\n", arg.c_str());
            Usage();
            return 2;
        }
    }
    (void)verbose;

    std::signal(SIGINT, SignalHandler);
    std::signal(SIGTERM, SignalHandler);
    std::atexit(SafeShutdown);
    std::set_terminate(TerminateHandler);

    const fs::path exe_dir = fs::absolute(argv[0]).parent_path();

    try {
        // ---- --device-id: prints the code the customer sends the vendor.
        // No config needed — it is a property of this machine only.
        if (device_id_flag) {
            std::printf("%s\n", droppoint::hw::DeviceCode(droppoint::hw::DeviceIdRoot()).c_str());
            return 0;
        }

        // ---- --license-status / --license-install: need the config dir only
        // to find <config>/license.key, not the YAML — resolve it loosely.
        if (license_status_flag || !license_install_file.empty()) {
            std::string cfg_dir = explicit_config.empty() ? "config" : explicit_config;
            if (!std::filesystem::exists(fs::path(cfg_dir) / "aircraft.yaml")) {
                try {
                    cfg_dir = ResolveConfigDir(explicit_config, exe_dir);
                } catch (...) {
                    cfg_dir = explicit_config.empty() ? "." : explicit_config;
                }
            }
            const std::string root = droppoint::hw::DeviceIdRoot();
            if (license_status_flag) {
                const auto s = droppoint::hw::CheckLicenseNow(
                    cfg_dir, droppoint::util::license::kEmbeddedPublicKeyHex, NowUnixS());
                std::printf("device: %s\n", s.device_code.c_str());
                std::printf("status: %s\n", LicenseStatusText(s).c_str());
                return LicenseAllowsArming(s) ? 0 : 1;
            }
            std::ifstream lf(license_install_file, std::ios::binary);
            if (!lf) {
                std::fprintf(stderr, "cannot read %s\n", license_install_file.c_str());
                return 1;
            }
            std::ostringstream lss;
            lss << lf.rdbuf();
            const auto r = droppoint::hw::InstallLicense(
                lss.str(), cfg_dir, droppoint::util::license::kEmbeddedPublicKeyHex,
                droppoint::util::license::UnixSecondsToLicenseDays(NowUnixS()), root);
            if (!r.ok) {
                std::fprintf(stderr, "license NOT installed: %s\n", r.error.c_str());
                return 1;
            }
            std::printf("license installed: %s\n", r.path.c_str());
            return 0;
        }

        // ---- --list-kits: catalogue dump, no config/link work unless the
        // user asked for the fit marks via --config --------------------------
        if (list_kits) {
            std::string model;
            if (!explicit_config.empty()) {
                model = droppoint::util::config::LoadAll(explicit_config).aircraft.model;
            }
            std::fputs(droppoint::util::FormatKitTable(model).c_str(), stdout);
            return 0;
        }

        // ---- config ---------------------------------------------------------
        const std::string config_dir = ResolveConfigDir(explicit_config, exe_dir);
        DP_LOG_INFO("main", std::string("droppoint build ") + droppoint::util::kBuildVersion +
                                " starting; config dir: " + config_dir);
        const Config cfg = droppoint::util::config::LoadAll(config_dir);

        // ---- license: computed once at startup; the guidance loop re-checks
        // cheaply via LicenseMonitor. Never throws — a failure is a status,
        // not a crash.
        droppoint::hw::LicenseMonitor license_monitor(
            config_dir, droppoint::util::license::kEmbeddedPublicKeyHex,
            droppoint::hw::DeviceIdRoot());
        // A license-check failure is a status, never a crash: Poll is
        // exception-free by design, but belt-and-braces here so a future
        // throw can't take down the flight loop.
        droppoint::hw::LicenseStatus license_status;
        try {
            license_status = license_monitor.Poll(NowUnixS());
        } catch (const std::exception& e) {
            DP_LOG_ERROR("main", std::string("license check threw: ") + e.what());
            license_status.kind = droppoint::hw::LicenseKind::kBadLicense;
            license_status.reason = "license check failed";
        }
        DP_LOG_INFO("main", "license: " + LicenseStatusText(license_status) +
                                " (device " + license_status.device_code + ")");

        // ---- --check-auth-chip: reset + probe 0x2A, no aircraft link --------
        if (check_auth_chip) {
            const auto& chip = cfg.aircraft.auth_chip;
            if (!chip.enabled) {
                std::printf(
                    "auth_chip is disabled for this aircraft (%s) — no "
                    "certified chip is expected on this build\n",
                    cfg.aircraft.model.c_str());
                return 0;
            }
            std::string reset_err;
            if (!droppoint::hw::PulseAuthChipReset(
                    chip.reset_gpio_chip, chip.reset_gpio_line,
                    chip.reset_pulse_ms, &reset_err)) {
                std::fprintf(stderr,
                             "warning: certified-chip reset failed: %s "
                             "(continuing — the chip may have its own reset "
                             "circuit)\n",
                             reset_err.c_str());
            }
            constexpr std::uint16_t kChipAddress = 0x2A;
            auto bus = droppoint::hw::MakeAuthChipBus(chip.i2c_device);
            if (!bus) {
                std::fprintf(stderr, "auth-chip probe is not supported on this platform\n");
                return 2;
            }
            const droppoint::hw::AuthChipStatus status =
                droppoint::hw::ProbeAuthChip(*bus, kChipAddress);
            std::printf("%s\n", droppoint::hw::FormatAuthChipResult(
                                    status, chip.i2c_device, kChipAddress)
                                    .c_str());
            return droppoint::hw::AuthChipExitCode(status);
        }

        // ---- log directory (fall back to ./data/logs, DPK layout) -----------
        std::string log_dir = cfg.system.log_directory;
        if (!DirIsWritable(log_dir)) {
            log_dir = "./data/logs";
            if (!DirIsWritable(log_dir)) {
                log_dir = "/tmp/droppoint-logs";
                std::filesystem::create_directories(log_dir);
            }
            DP_LOG_WARN("main", "system log_directory not writable; using " + log_dir);
        }
        DP_LOG_INFO("main", "log directory: " + log_dir);

        // ---- credentials ----------------------------------------------------
        std::vector<fs::path> cred_candidates;
        if (!explicit_credentials.empty()) cred_candidates.emplace_back(explicit_credentials);
        cred_candidates.emplace_back(fs::path(config_dir) / "credentials.yaml");
        cred_candidates.emplace_back("/etc/droppoint/credentials.yaml");
        std::string credentials_path;
        for (const auto& c : cred_candidates) {
            if (std::filesystem::exists(c)) {
                credentials_path = c.string();
                break;
            }
        }
        std::optional<droppoint::psdk::Credentials> creds;
        bool creds_parse_error = false;
        if (!credentials_path.empty()) {
            try {
                creds = droppoint::psdk::LoadCredentials(credentials_path);
                DP_LOG_INFO("main", "credentials loaded from " + credentials_path);
            } catch (const std::exception& e) {
                creds_parse_error = true;
                DP_LOG_ERROR("main", std::string("credentials parse failed: ") + e.what());
            }
        }

        // ---- widget UI files --------------------------------------------------
        std::vector<fs::path> asset_candidates = {fs::path(config_dir).parent_path() /
                                                      "assets" / "widget",
                                                  fs::path("/opt/droppoint/assets/widget")};
        std::string icon_dir;
        for (const auto& a : asset_candidates) {
            if (DirExists(a)) {
                icon_dir = a.string();
                break;
            }
        }
        // Widget files live in a private per-process dir (mkdtemp, 0700) —
        // never inside the shared log dir, where a root selftest would leave
        // files the service user cannot overwrite. The guard removes it on
        // exit; the PSDK only needs it while this process lives.
        const std::string widget_dir = MakePrivateScratchDir();
        ScratchDirGuard widget_dir_guard{widget_dir};
        bool widget_dir_ok = false;
        if (widget_dir.empty()) {
            DP_LOG_ERROR("main", "no writable base for the widget scratch dir "
                                 "(tried $RUNTIME_DIRECTORY, $TMPDIR, /tmp)");
        } else if (!icon_dir.empty()) {
            std::vector<std::string> payload_names;
            for (const auto& p : cfg.payloads) payload_names.push_back(p.name);
            try {
                droppoint::hw::GenerateWidgetDir(widget_dir, icon_dir, payload_names);
                widget_dir_ok = true;
                DP_LOG_INFO("main", "widget files generated at " + widget_dir +
                                        " (icons from " + icon_dir + ")");
            } catch (const std::exception& e) {
                DP_LOG_ERROR("main", std::string("widget dir generation failed: ") + e.what());
            }
        } else {
            DP_LOG_ERROR("main", "no widget icon assets found (searched " +
                                     (fs::path(config_dir).parent_path() / "assets" / "widget")
                                         .string() +
                                     ", /opt/droppoint/assets/widget)");
        }

        // ---- terrain ----------------------------------------------------------
        // dem_directory from system.yaml; fall back to tiles shipped inside
        // the config dir (DPK packages carry config/dem/) or the app dir.
        std::string dem_dir = cfg.system.dem_directory;
        if (!DirExists(dem_dir)) {
            for (const fs::path& alt : {fs::path(config_dir) / "dem",
                                        fs::path(config_dir).parent_path() / "data" / "dem"}) {
                if (DirExists(alt)) {
                    dem_dir = alt.string();
                    break;
                }
            }
            DP_LOG_INFO("main", "DEM directory: " + dem_dir);
        }
        droppoint::hw::TerrainProvider terrain({dem_dir,
                                                cfg.system.allow_raw_dem,
                                                cfg.system.allow_flat_terrain_fallback});

        // ---- release backend (created early so the safe-exit hooks cover it) --
        std::unique_ptr<droppoint::hw::PwmServoRelease> pwm_release;
        std::unique_ptr<droppoint::psdk::PsdkWidgetRelease> widget_release;
        std::unique_ptr<droppoint::app::ExternalOperatorRelease> ext_release;
        droppoint::hal::IRelease* release = nullptr;
        switch (cfg.aircraft.release.backend) {
            case droppoint::util::config::ReleaseBackend::kPwmServo:
                pwm_release = std::make_unique<droppoint::hw::PwmServoRelease>(
                    droppoint::hw::PwmServoConfig{cfg.aircraft.release.pwm_chip_path,
                                                  cfg.aircraft.release.pwm_channel,
                                                  cfg.aircraft.release.period_ns,
                                                  cfg.aircraft.release.safe_pulse_ns,
                                                  cfg.aircraft.release.release_pulse_ns});
                release = pwm_release.get();
                break;
            case droppoint::util::config::ReleaseBackend::kPsdkWidget:
                widget_release = std::make_unique<droppoint::psdk::PsdkWidgetRelease>(
                    cfg.aircraft.release);
                release = widget_release.get();
                break;
            case droppoint::util::config::ReleaseBackend::kExternalOperator:
            default:
                ext_release = std::make_unique<droppoint::app::ExternalOperatorRelease>();
                release = ext_release.get();
                break;
        }
        g_release_for_shutdown = release;

        // The atexit handler reads g_release_for_shutdown, but the object lives
        // in the unique_ptrs above — on ANY return from this scope they would
        // die first and the handler would fire on a dangling pointer. This
        // guard is declared last so it destructs FIRST: it drives the release
        // safe while it is still alive and then clears the global, so the
        // atexit handler becomes a no-op on every exit path (normal return,
        // early return, exception unwind).
        struct ReleaseShutdownGuard {
            ~ReleaseShutdownGuard() {
                SafeShutdown();
                g_release_for_shutdown = nullptr;
            }
        } release_guard;

        // ---- selftest --no-link: everything that needs no aircraft ----------
        if (selftest && no_link) {
            droppoint::hw::SelftestFacts si;
            si.config = &cfg;
            si.credentials_parsed = creds.has_value();
            si.credentials_placeholder =
                creds.has_value() && droppoint::psdk::IsExampleCredentials(*creds);
            si.credentials_path = credentials_path;
            si.credentials_parse_error = creds_parse_error;
            si.link = false;
            si.release = release;
            si.dem_tile_count = terrain.DemTileCount();
            si.widget_dir = widget_dir;
            si.widget_dir_ok = widget_dir_ok;
            si.auth_chip_i2c_node_present =
                cfg.aircraft.auth_chip.enabled &&
                fs::exists(cfg.aircraft.auth_chip.i2c_device);
            si.auth_chip_gpio_node_present =
                cfg.aircraft.auth_chip.enabled &&
                fs::exists(cfg.aircraft.auth_chip.reset_gpio_chip);
            si.uart_node_present = fs::exists(cfg.aircraft.uart_device);
            si.usb_bulk_node_present = fs::exists("/dev/usb-ffs/bulk1/ep1");
            si.board_model = ReadBoardModel();
            si.license_text = LicenseStatusText(license_status) + " (device " +
                              license_status.device_code + ")";
            si.license_expired = !LicenseAllowsArming(license_status);
            bool had_fail = false;
            std::string report = droppoint::hw::BuildSelftestReport(si, &had_fail);
            std::string save_path;
            if (!SaveSelftestReport(log_dir, report, &save_path)) {
                report += "[WARN] could not save this report to " + save_path + "\n";
            }
            std::fputs(report.c_str(), stdout);
            std::fflush(stdout);
            return had_fail ? 1 : 0;
        }

        // ---- everything below needs the aircraft link -----------------------
        if (!creds) {
            throw std::runtime_error(
                "no usable credentials (searched --credentials, <config>/credentials.yaml, "
                "/etc/droppoint/credentials.yaml)");
        }

        droppoint::psdk::RegisterPlatformHandlers(cfg.aircraft);

        const T_DjiUserInfo user_info = MakeUserInfo(*creds);
        CheckDji(DjiCore_Init(&user_info), "DjiCore_Init");

        T_DjiAircraftInfoBaseInfo base_info{};
        CheckDji(DjiAircraftInfo_GetBaseInfo(&base_info), "DjiAircraftInfo_GetBaseInfo");
        const char* reported =
            droppoint::hw::conv::ModelNameFromAircraftType(static_cast<int>(base_info.aircraftType));
        const std::string reported_model = reported ? reported : "unknown";
        const bool model_matches = (reported_model == cfg.aircraft.model);
        if (!model_matches) {
            throw std::runtime_error("aircraft model mismatch: FC reports '" + reported_model +
                                     "' but aircraft.yaml says '" + cfg.aircraft.model +
                                     "' — fix the profile, do not fly like this");
        }

        CheckDji(DjiCore_SetAlias("DropPoint"), "DjiCore_SetAlias");
        T_DjiFirmwareVersion fw{};
        fw.majorVersion = static_cast<uint8_t>(droppoint::util::kVersionMajor);
        fw.minorVersion = static_cast<uint8_t>(droppoint::util::kVersionMinor);
        fw.modifyVersion = static_cast<uint8_t>(droppoint::util::kVersionPatch);
        fw.debugVersion = 0;
        CheckDji(DjiCore_SetFirmwareVersion(fw), "DjiCore_SetFirmwareVersion");

        // ---- probe-widgets: needs the link, no guidance loop -----------------
        if (probe_position >= 0) {
            CheckDji(DjiCore_ApplicationStart(), "DjiCore_ApplicationStart");
            const std::string probe_dir = (fs::path(log_dir) / "probe").string();
            const int probe_rc = droppoint::psdk::ProbeWidgets(probe_position, probe_dir);
            // Files a root probe run leaves in the log dir must stay
            // writable by the service user.
            droppoint::hw::AdoptOwnerFromDir(probe_dir, log_dir);
            std::error_code probe_ec;
            for (const auto& entry :
                 std::filesystem::directory_iterator(probe_dir, probe_ec)) {
                droppoint::hw::AdoptOwnerFromDir(entry.path().string(), log_dir);
            }
            return probe_rc;
        }

        // ---- operator widgets -------------------------------------------------
        droppoint::hw::OperatorInputs operator_inputs(
            static_cast<int>(cfg.payloads.size()));
        if (widget_dir_ok) {
            droppoint::psdk::RegisterOperatorWidgets(operator_inputs, widget_dir);
        } else {
            DP_LOG_ERROR("main", "widgets NOT registered — operator UI will be empty");
        }

        if (widget_release) {
            widget_release->Init();
        }

        // ---- telemetry ---------------------------------------------------------
        droppoint::psdk::PsdkTelemetry telemetry;
        telemetry.Init();

        // ---- sight camera: the marker picture as a payload-camera video --
        // Registration must happen before DjiCore_ApplicationStart. Only on
        // a link mode with the USB-bulk half (config enforces this); skipped
        // on --probe-widgets and never reached under --selftest --no-link.
        // A registration failure degrades to the text window — never fatal.
        droppoint::sight::SightFeed sight_feed;
        std::unique_ptr<droppoint::psdk::SightCamera> sight_camera;
        std::string sight_error;
        const bool sight_link_bulk =
            cfg.aircraft.psdk_link_mode ==
                droppoint::util::config::PsdkLinkMode::kOnlyUsbBulk ||
            cfg.aircraft.psdk_link_mode ==
                droppoint::util::config::PsdkLinkMode::kUartAndUsbBulk;
        if (cfg.aircraft.sight.enabled && sight_link_bulk && probe_position < 0) {
            sight_camera = std::make_unique<droppoint::psdk::SightCamera>(
                cfg.aircraft.sight, sight_feed);
            if (!sight_camera->Register(&sight_error)) {
                DP_LOG_WARN("main", "sight camera not started: " + sight_error +
                                        " — continuing without the picture");
                sight_camera.reset();
            }
        }

        CheckDji(DjiCore_ApplicationStart(), "DjiCore_ApplicationStart");
        DP_LOG_INFO("main", "PSDK application started");
        if (sight_camera) sight_camera->Start();

        // ---- HAL adapters -------------------------------------------------------
        droppoint::psdk::PsdkGimbal gimbal(telemetry, cfg.aircraft.gimbal_yaw_source);
        droppoint::psdk::FloatingWindowDisplay display;

        droppoint::psdk::NullRangefinder null_rangefinder;
        std::unique_ptr<droppoint::psdk::PsdkRangefinder> psdk_rangefinder;
        droppoint::hal::IRangefinder* rangefinder = &null_rangefinder;
        if (cfg.aircraft.advanced_features && cfg.aircraft.rangefinder_present) {
            psdk_rangefinder = std::make_unique<droppoint::psdk::PsdkRangefinder>(
                cfg.aircraft.camera_mount_position);
            try {
                psdk_rangefinder->Init();
                rangefinder = psdk_rangefinder.get();
            } catch (const std::exception& e) {
                DP_LOG_WARN("main", std::string("rangefinder disabled: ") + e.what());
                psdk_rangefinder.reset();
            }
        }

        droppoint::hw::LoggingAudio logging_audio;
        std::unique_ptr<droppoint::psdk::HmsAudio> hms_audio;
        droppoint::hal::IAudio* audio = &logging_audio;
        if (cfg.aircraft.psdk_platform == droppoint::util::config::PsdkPlatform::kManifold3 &&
            cfg.aircraft.advanced_features) {
            hms_audio = std::make_unique<droppoint::psdk::HmsAudio>();
            try {
                hms_audio->Init();
                audio = hms_audio.get();
            } catch (const std::exception& e) {
                DP_LOG_WARN("main", std::string("HMS audio disabled: ") + e.what());
                hms_audio.reset();
            }
        }

        droppoint::hw::NullLiveview liveview;

        // ---- selftest WITH link -------------------------------------------------
        if (selftest) {
            droppoint::hw::SelftestFacts si;
            si.config = &cfg;
            si.credentials_parsed = true;
            si.credentials_placeholder = droppoint::psdk::IsExampleCredentials(*creds);
            si.credentials_path = credentials_path;
            si.link = true;
            si.model_matches = model_matches;
            si.aircraft_reported = reported_model;
            si.telemetry_present = true;
            for (const auto& t : telemetry.TopicStatus()) {
                si.topics.push_back({t.name, t.subscribed, t.frequency_hz, t.required});
            }
            si.gnss = telemetry.GetGnssStatus();
            si.rangefinder_initialised =
                psdk_rangefinder != nullptr && psdk_rangefinder->IsInitialised();
            si.release = release;
            si.dem_tile_count = terrain.DemTileCount();
            si.home_tie = terrain.HasHomeTie();
            si.home_tie_alt_m = terrain.HomeTieAltitudeM();
            si.widget_dir = widget_dir;
            si.widget_dir_ok = widget_dir_ok;
            si.auth_chip_i2c_node_present =
                cfg.aircraft.auth_chip.enabled &&
                fs::exists(cfg.aircraft.auth_chip.i2c_device);
            si.auth_chip_gpio_node_present =
                cfg.aircraft.auth_chip.enabled &&
                fs::exists(cfg.aircraft.auth_chip.reset_gpio_chip);
            si.uart_node_present = fs::exists(cfg.aircraft.uart_device);
            si.usb_bulk_node_present = fs::exists("/dev/usb-ffs/bulk1/ep1");
            si.sight_camera_registered =
                sight_camera ? 1 : (sight_error.empty() ? -1 : 0);
            si.sight_error = sight_error;
            si.board_model = ReadBoardModel();
            si.license_text = LicenseStatusText(license_status) + " (device " +
                              license_status.device_code + ")";
            si.license_expired = !LicenseAllowsArming(license_status);
            bool had_fail = false;
            std::string report = droppoint::hw::BuildSelftestReport(si, &had_fail);
            std::string save_path;
            if (!SaveSelftestReport(log_dir, report, &save_path)) {
                report += "[WARN] could not save this report to " + save_path + "\n";
            }
            std::fputs(report.c_str(), stdout);
            std::fflush(stdout);
            return had_fail ? 1 : 0;
        }

        // ---- guidance loop config ------------------------------------------------
        const std::string drops_path = (fs::path(log_dir) / "drops.csv").string();
        droppoint::util::DropLog drop_log(drops_path);
        // A root run (sudo selftest/debug) must not leave drops.csv root-owned
        // — the service user appends to it on every release.
        droppoint::hw::AdoptOwnerFromDir(drops_path, log_dir);

        droppoint::app::GuidanceLoopConfig loop_cfg;
        loop_cfg.gate_thresholds = cfg.system.gate_thresholds;
        if (cfg.payloads.empty()) {
            throw std::runtime_error("payloads.yaml defines no payload profiles");
        }
        loop_cfg.payload = cfg.payloads.front();
        loop_cfg.payloads = cfg.payloads;
        loop_cfg.dem_fn = [&terrain](double lat, double lon) {
            return terrain.Elevation(lat, lon);
        };
        loop_cfg.wind_alpha = cfg.system.wind_alpha;
        loop_cfg.rtk_required = cfg.aircraft.rtk_required;
        loop_cfg.ambient_temperature_c = cfg.system.ambient_temperature_c;
        loop_cfg.min_run_in_speed_mps = cfg.system.min_run_in_speed_mps;
        loop_cfg.release_hold_s = cfg.aircraft.release.hold_s;
        loop_cfg.wind.total_mass_kg =
            cfg.aircraft.mass_kg + cfg.aircraft.onboard_equipment_kg + loop_cfg.payload.mass_kg;
        loop_cfg.wind.cda_airframe = cfg.aircraft.cda_airframe;
        loop_cfg.wind.window_s = cfg.system.wind_window_s;
        loop_cfg.wind.min_hover_s = cfg.system.wind_min_hover_s;
        loop_cfg.wind.max_age_s = cfg.system.wind_max_age_s;
        loop_cfg.wind_model_calibrated = cfg.aircraft.airframe_calibrated;
        loop_cfg.drop_log = &drop_log;
        loop_cfg.monte_carlo_samples = cfg.system.monte_carlo_samples;
        loop_cfg.monte_carlo_rate_hz = cfg.system.monte_carlo_min_rate_hz;
        loop_cfg.floating_window_hz = cfg.system.floating_window_hz;
        loop_cfg.aircraft_mass_kg = cfg.aircraft.mass_kg;
        loop_cfg.onboard_equipment_kg = cfg.aircraft.onboard_equipment_kg;

        // Target source: gimbal crosshair raycast. Uses the first lens
        // profile that matches this airframe's camera_index = 0 stream.
        droppoint::core::projection::Intrinsics intrinsics{};
        if (!cfg.lenses.empty()) {
            intrinsics = cfg.lenses.front().intrinsics;
        }
        // ENU origin latches on the first >= 6-satellite fix inside Poll();
        // until then the loop just runs with a default origin and marks
        // aircraft state invalid (a no-fix aircraft cannot designate anyway).
        loop_cfg.origin = droppoint::core::geodesy::MakeEnuOrigin(droppoint::core::LatLonAlt{});
        droppoint::app::CrosshairTargetSource crosshair(
            telemetry, gimbal, intrinsics, loop_cfg.origin, loop_cfg.dem_fn,
            [&terrain](double lat, double lon) { return terrain.SourceFor(lat, lon); });

        droppoint::app::GuidanceLoop loop(telemetry, gimbal, *rangefinder, display, *audio,
                                          liveview, *release, {&crosshair}, loop_cfg);

        // License state into the loop: startup verdict + the 60 s device-id
        // splash on Pilot 2's floating window.
        loop.SetLicenseStatus(LicenseAllowsArming(license_status),
                              LicenseWindowLine(license_status));
        loop.ShowDeviceId(license_status.device_code, 60.0);

        droppoint::hw::SdNotifyReady();
        DP_LOG_INFO("main", "guidance loop running at " +
                                std::to_string(cfg.system.guidance_loop_hz) + " Hz");

        const auto tick_period = std::chrono::microseconds(
            static_cast<long long>(1e6 / cfg.system.guidance_loop_hz));
        bool home_tie_frozen = false;
        bool logged_airborne_no_tie = false;

        while (g_running) {
            const auto tick_start = std::chrono::steady_clock::now();
            telemetry.Poll();

            // Home tie: keep refreshing the recorded ground altitude while
            // the aircraft is on the ground; freeze at takeoff.
            const auto flight_status = telemetry.LatestFlightStatus();
            if (!home_tie_frozen && telemetry.HasEnuOrigin()) {
                const auto lla = telemetry.EnuOriginLla();
                const auto state = telemetry.GetAircraftState();
                if (flight_status.has_value() && *flight_status == 2) {
                    home_tie_frozen = true;
                    DP_LOG_INFO("main", "airborne — home tie frozen");
                } else if (state.valid) {
                    terrain.SetHomeTie(state.geodetic.lat_deg, state.geodetic.lon_deg,
                                       state.geodetic.alt_m_hae);
                }
            }
            if (flight_status.has_value() && *flight_status == 2 && !terrain.HasHomeTie() &&
                !logged_airborne_no_tie) {
                logged_airborne_no_tie = true;
                DP_LOG_WARN("main", "started already airborne — no home tie; terrain falls "
                                    "back per system.yaml rules");
            }

            // Feed the live status the widgets report back to Pilot 2.
            droppoint::hw::OperatorInputs::Status st;
            const auto mid = loop.Mission().Id();
            st.armed_or_countdown = (mid == droppoint::app::MissionStateId::kArmed ||
                                     mid == droppoint::app::MissionStateId::kCountdown);
            st.mode = loop.Mission().Mode();
            st.active_payload_index = loop.ActivePayloadIndex();
            st.ambient_temperature_c = loop.AmbientTemperatureC();
            st.surface_index = loop.SurfaceIndex();
            operator_inputs.UpdateStatus(st);

            // License re-check is cheap (mtime watch); a mid-flight expiry
            // blocks future ARM presses, never an in-progress drop or abort.
            try {
                const auto lic = license_monitor.Poll(NowUnixS());
                loop.SetLicenseStatus(LicenseAllowsArming(lic), LicenseWindowLine(lic));
            } catch (const std::exception& e) {
                DP_LOG_WARN("main", std::string("license poll threw: ") + e.what());
            }

            auto inputs = operator_inputs.Drain(NowUs());
            const auto solution = loop.Tick(inputs);
            (void)solution;

            // Hand the just-ticked sight to the video thread.
            if (sight_camera) sight_feed.Publish(loop.LastSight());

            droppoint::hw::SdNotifyWatchdog();

            const auto elapsed = std::chrono::steady_clock::now() - tick_start;
            if (elapsed < tick_period) {
                std::this_thread::sleep_for(tick_period - elapsed);
            }
        }

        DP_LOG_INFO("main", "shutting down");
        if (sight_camera) sight_camera->Stop();
        release->SetSafe();
        droppoint::hw::SdNotifyStopping();
        return 0;
    } catch (const std::exception& e) {
        DP_LOG_ERROR("main", std::string("fatal: ") + e.what());
        SafeShutdown();
        return 1;
    }
}
