#include "config.h"

#include "drop_kits.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <sstream>

#include "core/math_constants.h"

namespace droppoint::util::config {

namespace {

constexpr double kDegToRad = core::kPi / 180.0;

YAML::Node LoadFile(const std::string& path) {
    if (!std::filesystem::exists(path)) {
        throw ConfigError("config file not found: " + path);
    }
    try {
        return YAML::LoadFile(path);
    } catch (const YAML::Exception& e) {
        throw ConfigError("failed to parse " + path + ": " + e.what());
    }
}

template <typename T>
T RequireField(const YAML::Node& node, const std::string& field, const std::string& context) {
    if (!node[field]) {
        throw ConfigError(context + ": missing required field '" + field + "'");
    }
    try {
        return node[field].as<T>();
    } catch (const YAML::Exception&) {
        throw ConfigError(context + ": field '" + field + "' has the wrong type");
    }
}

template <typename T>
T OptionalField(const YAML::Node& node, const std::string& field, T default_value) {
    if (!node[field]) return default_value;
    return node[field].as<T>();
}

GimbalYawSource ParseYawSource(const std::string& s, const std::string& context) {
    if (s == "independent") return GimbalYawSource::kIndependent;
    if (s == "equals_aircraft_yaw") return GimbalYawSource::kEqualsAircraftYaw;
    throw ConfigError(context + ": gimbal_yaw_source must be 'independent' or 'equals_aircraft_yaw', got '" + s + "'");
}

PsdkLinkMode ParseLinkMode(const std::string& s, const std::string& context) {
    if (s == "only_uart") return PsdkLinkMode::kOnlyUart;
    if (s == "uart_and_usb_bulk") return PsdkLinkMode::kUartAndUsbBulk;
    if (s == "uart_and_network") return PsdkLinkMode::kUartAndNetwork;
    if (s == "only_usb_bulk") return PsdkLinkMode::kOnlyUsbBulk;
    if (s == "only_network") return PsdkLinkMode::kOnlyNetwork;
    throw ConfigError(context + ": unrecognised psdk_link_mode '" + s + "'");
}

PsdkPlatform ParsePsdkPlatform(const std::string& s, const std::string& context) {
    if (s == "generic_linux") return PsdkPlatform::kGenericLinux;
    if (s == "manifold3") return PsdkPlatform::kManifold3;
    throw ConfigError(context + ": psdk_platform must be 'generic_linux' or 'manifold3', got '" + s + "'");
}

ReleaseBackend ParseReleaseBackend(const std::string& s, const std::string& context) {
    if (s == "pwm_servo") return ReleaseBackend::kPwmServo;
    if (s == "external_operator") return ReleaseBackend::kExternalOperator;
    if (s == "psdk_widget") return ReleaseBackend::kPsdkWidget;
    throw ConfigError(
        context +
        ": release.backend must be 'pwm_servo', 'external_operator' or 'psdk_widget', got '" + s +
        "'");
}

const char* ReleaseBackendName(ReleaseBackend b) {
    switch (b) {
        case ReleaseBackend::kPwmServo: return "pwm_servo";
        case ReleaseBackend::kExternalOperator: return "external_operator";
        case ReleaseBackend::kPsdkWidget: return "psdk_widget";
    }
    return "?";
}

DefaultReleaseMode ParseDefaultReleaseMode(const std::string& s, const std::string& context) {
    if (s == "manual") return DefaultReleaseMode::kManual;
    if (s == "auto") return DefaultReleaseMode::kAuto;
    throw ConfigError(context + ": default_release_mode must be 'manual' or 'auto', got '" + s + "'");
}

}  // namespace

// Aircraft models this build supports. Anything else is almost certainly a
// typo that would silently load the wrong airframe parameters.
const std::vector<std::string>& KnownAircraftModels() {
    static const std::vector<std::string> models = {
        "M300_RTK", "M350_RTK", "M30", "M30T", "M3E", "M3T",
        "M4E",      "M4T",      "M4D", "M4TD", "M400",
    };
    return models;
}

AircraftConfig LoadAircraftConfig(const std::string& path) {
    const YAML::Node root = LoadFile(path);
    const std::string ctx = "aircraft.yaml";

    AircraftConfig cfg;
    cfg.model = RequireField<std::string>(root, "model", ctx);
    cfg.cda_airframe = RequireField<double>(root, "cda_airframe", ctx);
    cfg.mass_kg = RequireField<double>(root, "mass_kg", ctx);
    cfg.max_payload_kg = RequireField<double>(root, "max_payload_kg", ctx);
    cfg.onboard_equipment_kg = OptionalField(root, "onboard_equipment_kg", 0.0);
    cfg.airframe_calibrated = OptionalField(root, "airframe_calibrated", false);
    cfg.gimbal_yaw_source =
        ParseYawSource(RequireField<std::string>(root, "gimbal_yaw_source", ctx), ctx);
    cfg.rangefinder_present = OptionalField(root, "rangefinder_present", false);
    cfg.rtk_required = OptionalField(root, "rtk_required", false);
    cfg.psdk_platform =
        ParsePsdkPlatform(OptionalField<std::string>(root, "psdk_platform", "generic_linux"), ctx);
    cfg.advanced_features = OptionalField(root, "advanced_features", false);
    cfg.liveview_marker = OptionalField(root, "liveview_marker", false);
    cfg.uart_device = OptionalField<std::string>(root, "uart_device", "/dev/ttyUSB0");
    cfg.uart_usb_vid = OptionalField(root, "uart_usb_vid", 0x0403);
    cfg.uart_usb_pid = OptionalField(root, "uart_usb_pid", 0x6001);
    cfg.camera_mount_position = OptionalField(root, "camera_mount_position", 1);
    cfg.psdk_link_mode =
        ParseLinkMode(OptionalField<std::string>(root, "psdk_link_mode", "only_uart"), ctx);
    cfg.baud_rate = OptionalField(root, "baud_rate", 921600);
    cfg.pps_available = OptionalField(root, "pps_available", false);

    if (root["auth_chip"]) {
        const YAML::Node a = root["auth_chip"];
        cfg.auth_chip.enabled = OptionalField(a, "enabled", cfg.auth_chip.enabled);
        cfg.auth_chip.i2c_device =
            OptionalField<std::string>(a, "i2c_device", cfg.auth_chip.i2c_device);
        cfg.auth_chip.reset_gpio_chip = OptionalField<std::string>(
            a, "reset_gpio_chip", cfg.auth_chip.reset_gpio_chip);
        cfg.auth_chip.reset_gpio_line =
            OptionalField(a, "reset_gpio_line", cfg.auth_chip.reset_gpio_line);
        cfg.auth_chip.reset_pulse_ms =
            OptionalField(a, "reset_pulse_ms", cfg.auth_chip.reset_pulse_ms);
    }
    if (cfg.auth_chip.enabled && cfg.auth_chip.i2c_device.empty()) {
        throw ConfigError(ctx + ": auth_chip.i2c_device must be non-empty when "
                                "auth_chip is enabled");
    }
    if (cfg.auth_chip.enabled && cfg.psdk_platform == PsdkPlatform::kManifold3) {
        throw ConfigError(
            ctx + ": auth_chip must not be enabled on Manifold 3 — the certified "
                  "chip is inside DJI's own cable path there");
    }
    // On the M400 the certified chip is inside DJI's E-Port V2 coaxial
    // cable — nothing for a companion computer to wire or reset.
    if (cfg.auth_chip.enabled && cfg.model == "M400") {
        throw ConfigError(
            ctx + ": auth_chip must not be enabled on the M400 — the certified "
                  "chip is inside DJI's E-Port V2 coaxial cable");
    }
    if (root["sight"]) {
        const YAML::Node s = root["sight"];
        const std::string sctx = ctx + " (sight)";
        cfg.sight.enabled = OptionalField(s, "enabled", cfg.sight.enabled);
        cfg.sight.width = OptionalField(s, "width", cfg.sight.width);
        cfg.sight.height = OptionalField(s, "height", cfg.sight.height);
        cfg.sight.fps = OptionalField(s, "fps", cfg.sight.fps);
        cfg.sight.bitrate_kbps = OptionalField(s, "bitrate_kbps", cfg.sight.bitrate_kbps);
        const bool known_size =
            (cfg.sight.width == 1280 && cfg.sight.height == 720) ||
            (cfg.sight.width == 960 && cfg.sight.height == 540);
        if (!known_size) {
            throw ConfigError(sctx + ": size must be 1280x720 or 960x540, got " +
                              std::to_string(cfg.sight.width) + "x" +
                              std::to_string(cfg.sight.height));
        }
        if (cfg.sight.fps < 5 || cfg.sight.fps > 25) {
            throw ConfigError(sctx + ": fps must be between 5 and 25, got " +
                              std::to_string(cfg.sight.fps));
        }
        if (cfg.sight.bitrate_kbps < 300 || cfg.sight.bitrate_kbps > 6000) {
            throw ConfigError(sctx + ": bitrate_kbps must be between 300 and 6000, got " +
                              std::to_string(cfg.sight.bitrate_kbps));
        }
    }
    // The sight is sent to Pilot 2 as a DJI-H264 video stream, and video
    // only travels the USB-bulk link — UART alone cannot carry it.
    if (cfg.sight.enabled &&
        cfg.psdk_link_mode != PsdkLinkMode::kOnlyUsbBulk &&
        cfg.psdk_link_mode != PsdkLinkMode::kUartAndUsbBulk) {
        throw ConfigError(
            ctx + ": sight.enabled needs a USB-bulk aircraft link — set "
                  "psdk_link_mode to 'only_usb_bulk' or 'uart_and_usb_bulk', or "
                  "sight.enabled to false");
    }

    if (root["release"]) {
        const YAML::Node r = root["release"];
        const std::string rctx = ctx + " (release)";
        cfg.release.backend = ParseReleaseBackend(
            OptionalField<std::string>(r, "backend", "pwm_servo"), rctx);
        cfg.release.description = OptionalField<std::string>(r, "description", "");
        cfg.release.kit = OptionalField<std::string>(r, "kit", "");
        cfg.release.hold_s = OptionalField(r, "hold_s", cfg.release.hold_s);
        cfg.release.mount_limit_kg =
            OptionalField(r, "mount_limit_kg", cfg.release.mount_limit_kg);
        if (cfg.release.mount_limit_kg < 0.0) {
            throw ConfigError(rctx + ": mount_limit_kg must not be negative");
        }
        if (r["pwm"]) {
            const YAML::Node pwm = r["pwm"];
            cfg.release.pwm_chip_path = OptionalField<std::string>(pwm, "chip_path", cfg.release.pwm_chip_path);
            cfg.release.pwm_channel = OptionalField(pwm, "channel", cfg.release.pwm_channel);
            cfg.release.period_ns = OptionalField(pwm, "period_ns", cfg.release.period_ns);
            cfg.release.safe_pulse_ns = OptionalField(pwm, "safe_pulse_ns", cfg.release.safe_pulse_ns);
            cfg.release.release_pulse_ns = OptionalField(pwm, "release_pulse_ns", cfg.release.release_pulse_ns);
        }
        if (r["widget"]) {
            const YAML::Node w = r["widget"];
            const std::string wctx = rctx + " (widget)";
            cfg.release.widget_mount_position = RequireField<int>(w, "mount_position", wctx);
            cfg.release.widget_index = RequireField<int>(w, "index", wctx);
            cfg.release.widget_type = OptionalField<std::string>(w, "type", cfg.release.widget_type);
            cfg.release.widget_fire_value = OptionalField(w, "fire_value", cfg.release.widget_fire_value);
            cfg.release.widget_safe_value = OptionalField(w, "safe_value", cfg.release.widget_safe_value);
            if (cfg.release.widget_type != "button" && cfg.release.widget_type != "switch") {
                throw ConfigError(wctx + ": type must be 'button' or 'switch', got '" +
                                  cfg.release.widget_type + "'");
            }
        }
        if (cfg.release.backend == ReleaseBackend::kPsdkWidget && !r["widget"]) {
            throw ConfigError(rctx + ": backend 'psdk_widget' requires a release.widget map "
                              "(mount_position, index, type) — see docs/CZI-DROP-KITS.md");
        }
    }

    bool known_model = false;
    for (const auto& m : KnownAircraftModels()) {
        if (cfg.model == m) known_model = true;
    }
    if (!known_model) {
        throw ConfigError(ctx + ": unknown model '" + cfg.model +
                          "' (expected one of M300_RTK, M350_RTK, M30, M30T, M3E, M3T, M4E, M4T, "
                          "M4D, M4TD, M400)");
    }
    if (cfg.mass_kg <= 0.0) throw ConfigError(ctx + ": mass_kg must be positive");
    if (cfg.cda_airframe <= 0.0) throw ConfigError(ctx + ": cda_airframe must be positive");
    if (cfg.max_payload_kg <= 0.0) throw ConfigError(ctx + ": max_payload_kg must be positive");
    if (cfg.release.hold_s <= 0.0) throw ConfigError(ctx + ": release.hold_s must be positive");
    // The Widget Manager (control of another payload's widgets) is only
    // available on the Matrice 400 — see docs/CZI-DROP-KITS.md.
    if (cfg.release.backend == ReleaseBackend::kPsdkWidget && cfg.model != "M400") {
        throw ConfigError(ctx + ": release.backend 'psdk_widget' is only valid for model 'M400', got '" +
                          cfg.model + "'");
    }
    return cfg;
}

std::vector<core::PayloadProfile> LoadPayloadsConfig(const std::string& path) {
    const YAML::Node root = LoadFile(path);
    const std::string ctx = "payloads.yaml";
    if (!root["payloads"] || !root["payloads"].IsSequence()) {
        throw ConfigError(ctx + ": expected a top-level 'payloads' sequence");
    }

    std::vector<core::PayloadProfile> profiles;
    for (const auto& node : root["payloads"]) {
        const std::string name = RequireField<std::string>(node, "name", ctx);
        const std::string item_ctx = ctx + " (payload '" + name + "')";

        core::PayloadProfile p;
        p.name = name;
        p.mass_kg = RequireField<double>(node, "mass_kg", item_ctx);
        p.cda_free = RequireField<double>(node, "cda_free", item_ctx);
        if (node["cda_deployed"]) p.cda_deployed = node["cda_deployed"].as<double>();
        if (node["deploy_delay_s"]) p.deploy_delay_s = node["deploy_delay_s"].as<double>();
        p.min_release_agl_m = OptionalField(node, "min_release_agl_m", 0.0);
        p.max_release_agl_m = OptionalField(node, "max_release_agl_m", 1e9);
        p.crosswind_limit_mps = OptionalField(node, "crosswind_limit_mps", 1e9);
        p.target_radius_m = OptionalField(node, "target_radius_m", 0.0);
        p.mechanism_delay_s = OptionalField(node, "mechanism_delay_s", 0.0);
        p.calibrated = OptionalField(node, "calibrated", false);
        p.calibration_date = OptionalField<std::string>(node, "calibration_date", "");

        if (p.mass_kg <= 0.0) throw ConfigError(item_ctx + ": mass_kg must be positive");
        if (p.cda_free <= 0.0) throw ConfigError(item_ctx + ": cda_free must be positive");
        if (p.target_radius_m <= 0.0) throw ConfigError(item_ctx + ": target_radius_m must be positive");
        if (p.cda_deployed.has_value() != p.deploy_delay_s.has_value()) {
            throw ConfigError(item_ctx + ": cda_deployed and deploy_delay_s must both be set or both omitted");
        }
        profiles.push_back(std::move(p));
    }
    if (profiles.empty()) throw ConfigError(ctx + ": at least one payload profile is required");
    return profiles;
}

std::vector<LensProfile> LoadLensesConfig(const std::string& path) {
    const YAML::Node root = LoadFile(path);
    const std::string ctx = "lenses.yaml";
    if (!root["lenses"] || !root["lenses"].IsSequence()) {
        throw ConfigError(ctx + ": expected a top-level 'lenses' sequence");
    }

    std::vector<LensProfile> lenses;
    for (const auto& node : root["lenses"]) {
        LensProfile lens;
        lens.aircraft_model = RequireField<std::string>(node, "aircraft_model", ctx);
        lens.camera_index = OptionalField(node, "camera_index", 0);
        lens.stream_source = RequireField<std::string>(node, "stream_source", ctx);
        const std::string item_ctx =
            ctx + " (" + lens.aircraft_model + "/" + lens.stream_source + ")";

        core::projection::Intrinsics& intr = lens.intrinsics;
        intr.image_width_px = RequireField<double>(node, "image_width_px", item_ctx);
        intr.image_height_px = RequireField<double>(node, "image_height_px", item_ctx);
        intr.hfov_rad = RequireField<double>(node, "hfov_deg", item_ctx) * kDegToRad;
        intr.vfov_rad = RequireField<double>(node, "vfov_deg", item_ctx) * kDegToRad;
        intr.c_x = OptionalField(node, "principal_point_x_px", intr.image_width_px / 2.0);
        intr.c_y = OptionalField(node, "principal_point_y_px", intr.image_height_px / 2.0);

        if (node["k1"] || node["k2"] || node["k3"] || node["p1"] || node["p2"]) {
            intr.has_distortion = true;
            intr.k1 = OptionalField(node, "k1", 0.0);
            intr.k2 = OptionalField(node, "k2", 0.0);
            intr.k3 = OptionalField(node, "k3", 0.0);
            intr.p1 = OptionalField(node, "p1", 0.0);
            intr.p2 = OptionalField(node, "p2", 0.0);
        }

        lens.calibration_date = OptionalField<std::string>(node, "calibration_date", "");
        lens.calibrated = !lens.calibration_date.empty();
        lenses.push_back(std::move(lens));
    }
    return lenses;
}

SystemConfig LoadSystemConfig(const std::string& path) {
    const YAML::Node root = LoadFile(path);
    const std::string ctx = "system.yaml";

    SystemConfig cfg;
    if (root["gates"]) {
        const YAML::Node g = root["gates"];
        auto& th = cfg.gate_thresholds;
        th.target_max_age_s = OptionalField(g, "target_max_age_s", th.target_max_age_s);
        th.depression_warn_rad = OptionalField(g, "depression_warn_deg", 30.0) * kDegToRad;
        th.depression_refuse_rad = OptionalField(g, "depression_refuse_deg", 15.0) * kDegToRad;
        th.nominal_max_agl_m = OptionalField(g, "nominal_max_agl_m", th.nominal_max_agl_m);
        th.min_gnss_satellites = OptionalField(g, "min_gnss_satellites", th.min_gnss_satellites);
        th.max_telemetry_age_s = OptionalField(g, "max_telemetry_age_s", th.max_telemetry_age_s);
        th.max_acceleration_mps2 = OptionalField(g, "max_acceleration_mps2", th.max_acceleration_mps2);
        th.max_solution_divergence_m =
            OptionalField(g, "max_solution_divergence_m", th.max_solution_divergence_m);
        th.gust_sigma_warn_mps = OptionalField(g, "gust_sigma_warn_mps", th.gust_sigma_warn_mps);
    }

    cfg.guidance_loop_hz = OptionalField(root, "guidance_loop_hz", 10.0);
    cfg.floating_window_hz = OptionalField(root, "floating_window_hz", 2.0);
    cfg.monte_carlo_samples = OptionalField(root, "monte_carlo_samples", 200);
    cfg.monte_carlo_min_rate_hz = OptionalField(root, "monte_carlo_min_rate_hz", 1.0);
    cfg.video_telemetry_offset_ms = OptionalField(root, "video_telemetry_offset_ms", 0.0);
    cfg.log_directory = OptionalField<std::string>(root, "log_directory", cfg.log_directory);
    cfg.dem_directory = OptionalField<std::string>(root, "dem_directory", cfg.dem_directory);
    cfg.units = OptionalField<std::string>(root, "units", cfg.units);
    cfg.auto_mode_max_solution_divergence_m =
        OptionalField(root, "auto_mode_max_solution_divergence_m", cfg.auto_mode_max_solution_divergence_m);
    cfg.ambient_temperature_c = OptionalField(root, "ambient_temperature_c", cfg.ambient_temperature_c);
    cfg.min_run_in_speed_mps = OptionalField(root, "min_run_in_speed_mps", cfg.min_run_in_speed_mps);
    cfg.wind_alpha = OptionalField(root, "wind_alpha", cfg.wind_alpha);
    cfg.allow_flat_terrain_fallback =
        OptionalField(root, "allow_flat_terrain_fallback", cfg.allow_flat_terrain_fallback);
    if (root["terrain"]) {
        cfg.allow_raw_dem =
            OptionalField(root["terrain"], "allow_raw_dem", cfg.allow_raw_dem);
    }
    cfg.default_release_mode = ParseDefaultReleaseMode(
        OptionalField<std::string>(root, "default_release_mode", "manual"), ctx);

    if (root["wind"]) {
        const YAML::Node w = root["wind"];
        cfg.wind_window_s = OptionalField(w, "window_s", cfg.wind_window_s);
        cfg.wind_min_hover_s = OptionalField(w, "min_hover_s", cfg.wind_min_hover_s);
        cfg.wind_max_age_s = OptionalField(w, "max_age_s", cfg.wind_max_age_s);
    }

    if (cfg.guidance_loop_hz <= 0.0) throw ConfigError(ctx + ": guidance_loop_hz must be positive");
    return cfg;
}

Config LoadAll(const std::string& config_dir) {
    namespace fs = std::filesystem;
    Config cfg;
    cfg.aircraft = LoadAircraftConfig((fs::path(config_dir) / "aircraft.yaml").string());
    cfg.payloads = LoadPayloadsConfig((fs::path(config_dir) / "payloads.yaml").string());
    cfg.lenses = LoadLensesConfig((fs::path(config_dir) / "lenses.yaml").string());
    cfg.system = LoadSystemConfig((fs::path(config_dir) / "system.yaml").string());

    // Drop-kit validation: when release.kit names a catalogue entry it must
    // fit this aircraft model, allow this backend, and be rated for every
    // payload it would carry (see docs/DROP-KITS.md).
    if (!cfg.aircraft.release.kit.empty()) {
        const DropKit* kit = FindDropKit(cfg.aircraft.release.kit);
        if (kit == nullptr) {
            std::ostringstream ids;
            for (size_t i = 0; i < DropKitCatalogue().size(); ++i) {
                if (i) ids << ", ";
                ids << DropKitCatalogue()[i].id;
            }
            throw ConfigError("aircraft.yaml: unknown release.kit '" +
                              cfg.aircraft.release.kit + "' — valid ids: " + ids.str());
        }
        const auto& models = kit->aircraft_models;
        if (std::find(models.begin(), models.end(), cfg.aircraft.model) == models.end()) {
            const auto fitting = KitsForModel(cfg.aircraft.model);
            std::ostringstream msg;
            msg << "aircraft.yaml: release.kit '" << kit->id << "' (" << kit->maker << " "
                << kit->model << ") does not fit aircraft model '" << cfg.aircraft.model
                << "'";
            if (fitting.empty()) {
                msg << " — no kit in the catalogue fits '" << cfg.aircraft.model << "'";
            } else {
                msg << " — kits that fit '" << cfg.aircraft.model << "':";
                for (const auto* f : fitting) msg << " " << f->id;
            }
            throw ConfigError(msg.str());
        }
        const auto& allowed = kit->backends;
        if (std::find(allowed.begin(), allowed.end(), cfg.aircraft.release.backend) ==
            allowed.end()) {
            std::ostringstream msg;
            msg << "aircraft.yaml: release.backend '"
                << ReleaseBackendName(cfg.aircraft.release.backend)
                << "' is not supported by drop kit '" << kit->id << "' (supports:";
            for (const auto b : allowed) {
                msg << " " << ReleaseBackendName(b);
            }
            msg << ")";
            throw ConfigError(msg.str());
        }
        if (kit->max_load_per_hook_kg > 0.0) {
            for (const auto& p : cfg.payloads) {
                if (p.mass_kg > kit->max_load_per_hook_kg) {
                    std::ostringstream msg;
                    msg << "payloads.yaml: payload '" << p.name << "' (" << std::fixed
                        << std::setprecision(3) << p.mass_kg
                        << " kg) exceeds drop kit '" << kit->id
                        << "' max load per hook (" << kit->max_load_per_hook_kg << " kg)";
                    throw ConfigError(msg.str());
                }
            }
        }
        if (cfg.aircraft.release.description.empty()) {
            cfg.aircraft.release.description =
                kit->maker + " " + kit->model + " (" + kit->trigger + ")";
        }
    }

    // Mount-connector load limit: the kit plus everything on its hooks at
    // once must not exceed the limit of the gimbal connector it hangs from
    // (DJI Matrice 400: 1.4 kg single / 0.95 kg dual / 3–6 kg third).
    if (cfg.aircraft.release.mount_limit_kg > 0.0) {
        const DropKit* kit = cfg.aircraft.release.kit.empty()
                                 ? nullptr
                                 : FindDropKit(cfg.aircraft.release.kit);
        const double kit_weight = kit != nullptr ? kit->weight_kg : 0.0;
        const std::string kit_id = kit != nullptr ? kit->id : "<none>";
        for (const auto& p : cfg.payloads) {
            if (kit_weight + p.mass_kg >
                cfg.aircraft.release.mount_limit_kg + 1e-9) {
                std::ostringstream msg;
                msg << "payloads.yaml: payload '" << p.name << "' (" << std::fixed
                    << std::setprecision(3) << p.mass_kg << " kg) plus drop kit '"
                    << kit_id << "' (" << kit_weight
                    << " kg) exceeds aircraft.yaml release.mount_limit_kg ("
                    << cfg.aircraft.release.mount_limit_kg
                    << " kg) — the load limit of the connector the kit hangs from";
                throw ConfigError(msg.str());
            }
        }
    }

    bool found_matching_lens = false;
    for (const auto& lens : cfg.lenses) {
        if (lens.aircraft_model == cfg.aircraft.model) found_matching_lens = true;
    }
    if (!found_matching_lens) {
        throw ConfigError("lenses.yaml: no lens profile found for aircraft model '" + cfg.aircraft.model +
                           "' declared in aircraft.yaml");
    }

    // Cross-validation: every payload plus the fixed onboard equipment must
    // fit inside the aircraft's declared releasable-weight limit.
    for (const auto& p : cfg.payloads) {
        if (p.mass_kg + cfg.aircraft.onboard_equipment_kg > cfg.aircraft.max_payload_kg) {
            throw ConfigError("payloads.yaml: payload '" + p.name + "' (" +
                              std::to_string(p.mass_kg) + " kg) + onboard_equipment_kg (" +
                              std::to_string(cfg.aircraft.onboard_equipment_kg) +
                              " kg) exceeds aircraft.yaml max_payload_kg (" +
                              std::to_string(cfg.aircraft.max_payload_kg) + " kg)");
        }
    }

    // AUTO as the default mode is meaningless when the release hardware can
    // only be actuated by the operator in DJI Pilot.
    if (cfg.system.default_release_mode == DefaultReleaseMode::kAuto &&
        cfg.aircraft.release.backend == ReleaseBackend::kExternalOperator) {
        throw ConfigError(
            "system.yaml: default_release_mode 'auto' is incompatible with "
            "aircraft.yaml release.backend 'external_operator'");
    }
    return cfg;
}

}  // namespace droppoint::util::config
