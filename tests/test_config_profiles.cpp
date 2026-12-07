// tests/test_config_profiles.cpp
//
// Loads the shipped config directories (root + aircraft profiles) and
// verifies the cross-validation rules in util::config::LoadAll: payload
// weight vs max_payload_kg, the aircraft-model allowlist, and the
// auto-default vs operator-actuated-backend conflict.
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "test_framework.h"
#include "util/config.h"

using namespace droppoint;

namespace {

namespace fs = std::filesystem;

std::string ConfigRoot() { return DROPPOINT_CONFIG_DIR; }

// Copies a shipped profile dir to a temp location and applies a text
// replacement inside one file, so negative cases mutate a known-good
// config rather than depending on hand-written fixtures.
fs::path MutateProfile(const std::string& src_dir, const std::string& case_name,
                       const std::string& file_name, const std::string& from,
                       const std::string& to) {
    const fs::path dst = fs::temp_directory_path() / ("droppoint_cfg_" + case_name);
    fs::remove_all(dst);
    fs::create_directories(dst);
    for (const char* f : {"aircraft.yaml", "payloads.yaml", "lenses.yaml", "system.yaml"}) {
        fs::copy_file(fs::path(src_dir) / f, dst / f, fs::copy_options::overwrite_existing);
    }

    const fs::path target = dst / file_name;
    std::ifstream in(target);
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    in.close();
    const auto pos = text.find(from);
    REQUIRE(pos != std::string::npos);
    text.replace(pos, from.size(), to);
    std::ofstream out(target, std::ios::trunc);
    out << text;
    return dst;
}

// Copies a shipped profile dir and overlays its variants/manifold3
// aircraft.yaml — the same file droppoint-make-dpk and package_dpk.sh
// apply — so the Manifold 3 variant can be validated directly.
fs::path OverlayManifoldVariant(const std::string& src_dir,
                                const std::string& case_name) {
    const fs::path dst = fs::temp_directory_path() / ("droppoint_cfg_" + case_name);
    fs::remove_all(dst);
    fs::create_directories(dst);
    for (const char* f : {"aircraft.yaml", "payloads.yaml", "lenses.yaml", "system.yaml"}) {
        fs::copy_file(fs::path(src_dir) / f, dst / f, fs::copy_options::overwrite_existing);
    }
    fs::copy_file(fs::path(src_dir) / "variants/manifold3/aircraft.yaml",
                  dst / "aircraft.yaml", fs::copy_options::overwrite_existing);
    return dst;
}

bool LoadFailsWith(const fs::path& dir, const std::string& needle) {
    try {
        util::config::LoadAll(dir.string());
    } catch (const util::config::ConfigError& e) {
        return std::string(e.what()).find(needle) != std::string::npos;
    }
    return false;
}

}  // namespace

TEST_CASE("Config: root config dir loads") {
    const auto cfg = util::config::LoadAll(ConfigRoot());
    REQUIRE(cfg.aircraft.max_payload_kg > 0.0);
    REQUIRE(!cfg.payloads.empty());
    for (const auto& p : cfg.payloads) {
        REQUIRE(p.mass_kg + cfg.aircraft.onboard_equipment_kg <= cfg.aircraft.max_payload_kg);
    }
}

TEST_CASE("Config: profiles/m4t loads") {
    const auto cfg = util::config::LoadAll(ConfigRoot() + "/profiles/m4t");
    REQUIRE(cfg.aircraft.model == "M4T");
    REQUIRE(cfg.aircraft.release.backend == util::config::ReleaseBackend::kExternalOperator);
    REQUIRE(!cfg.payloads.empty());
    // UART pins carry the link as before, plus the computer as a USB-bulk
    // device on the E-Port kit's USB port for the sight picture.
    REQUIRE(cfg.aircraft.psdk_link_mode == util::config::PsdkLinkMode::kUartAndUsbBulk);
    REQUIRE(cfg.aircraft.sight.enabled);
}

TEST_CASE("Config: profiles/m400 loads") {
    const auto cfg = util::config::LoadAll(ConfigRoot() + "/profiles/m400");
    REQUIRE(cfg.aircraft.model == "M400");
    REQUIRE(cfg.aircraft.release.backend == util::config::ReleaseBackend::kExternalOperator);
    REQUIRE(!cfg.payloads.empty());
    // the shipped build is the Raspberry Pi on the E-Port V2 kit — USB-bulk
    // link (the one USB function E-Port V2 allows at a time, and the only
    // one carrying the sight), no DJI advanced features; Manifold 3 is the
    // variants/ overlay. uart_* stays for the only_uart fallback.
    REQUIRE(cfg.aircraft.psdk_platform == util::config::PsdkPlatform::kGenericLinux);
    REQUIRE(cfg.aircraft.psdk_link_mode == util::config::PsdkLinkMode::kOnlyUsbBulk);
    REQUIRE(cfg.aircraft.sight.enabled);
    REQUIRE(cfg.aircraft.sight.width == 1280);
    REQUIRE(cfg.aircraft.sight.height == 720);
    REQUIRE(cfg.aircraft.sight.fps == 10);
    REQUIRE(cfg.aircraft.sight.bitrate_kbps == 1500);
    REQUIRE(!cfg.aircraft.advanced_features);
    REQUIRE(cfg.aircraft.uart_device == "/dev/serial0");
    REQUIRE(cfg.aircraft.release.mount_limit_kg == 3.0);
}

TEST_CASE("Config: m400 Manifold 3 variant overlay loads") {
    const auto dir = OverlayManifoldVariant(ConfigRoot() + "/profiles/m400",
                                            "m400manifold");
    const auto cfg = util::config::LoadAll(dir.string());
    REQUIRE(cfg.aircraft.psdk_platform == util::config::PsdkPlatform::kManifold3);
    REQUIRE(cfg.aircraft.psdk_link_mode == util::config::PsdkLinkMode::kOnlyUsbBulk);
    REQUIRE(cfg.aircraft.sight.enabled);
    REQUIRE(cfg.aircraft.advanced_features);
    REQUIRE(cfg.aircraft.release.kit == "czi_th4");
}

TEST_CASE("Config: root config dir has no sight block — sight off") {
    const auto cfg = util::config::LoadAll(ConfigRoot());
    REQUIRE(!cfg.aircraft.sight.enabled);
}

TEST_CASE("Config: sight.enabled on a UART-only link is rejected naming both settings") {
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m4t", "sight_uart",
                                   "aircraft.yaml",
                                   "psdk_link_mode: \"uart_and_usb_bulk\"",
                                   "psdk_link_mode: \"only_uart\"");
    REQUIRE(LoadFailsWith(dir, "sight.enabled"));
    REQUIRE(LoadFailsWith(dir, "psdk_link_mode"));
}

TEST_CASE("Config: bad sight size / fps / bitrate are rejected") {
    auto dir = MutateProfile(ConfigRoot() + "/profiles/m400", "sight_size",
                             "aircraft.yaml", "height: 720", "height: 640");
    REQUIRE(LoadFailsWith(dir, "960x540"));

    dir = MutateProfile(ConfigRoot() + "/profiles/m400", "sight_fps",
                        "aircraft.yaml", "fps: 10", "fps: 30");
    REQUIRE(LoadFailsWith(dir, "fps"));

    dir = MutateProfile(ConfigRoot() + "/profiles/m400", "sight_rate",
                        "aircraft.yaml", "bitrate_kbps: 1500", "bitrate_kbps: 9000");
    REQUIRE(LoadFailsWith(dir, "bitrate_kbps"));
}

TEST_CASE("Config: sight.enabled: false is fine on a UART-only link") {
    auto dir = MutateProfile(ConfigRoot() + "/profiles/m4t", "sight_off_uart",
                             "aircraft.yaml", "sight:\n  enabled: true",
                             "sight:\n  enabled: false");
    dir = MutateProfile(dir.string(), "sight_off_uart2", "aircraft.yaml",
                        "psdk_link_mode: \"uart_and_usb_bulk\"",
                        "psdk_link_mode: \"only_uart\"");
    const auto cfg = util::config::LoadAll(dir.string());
    REQUIRE(!cfg.aircraft.sight.enabled);
    REQUIRE(cfg.aircraft.psdk_link_mode == util::config::PsdkLinkMode::kOnlyUart);
}

TEST_CASE("Config: overweight payload rejected and names the payload") {
    // m4t budget: max 0.200 - equipment 0.110 = 0.090 kg; 0.150 exceeds it.
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m4t", "overweight", "payloads.yaml",
                                   "mass_kg: 0.080", "mass_kg: 0.150");
    REQUIRE(LoadFailsWith(dir, "med_pouch_80g"));
}

TEST_CASE("Config: unknown aircraft model rejected") {
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m4t", "badmodel", "aircraft.yaml",
                                   "model: \"M4T\"", "model: \"M999\"");
    REQUIRE(LoadFailsWith(dir, "M999"));
}

TEST_CASE("Config: auto default + external_operator backend rejected") {
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m4t", "auto_external", "system.yaml",
                                   "default_release_mode: \"manual\"",
                                   "default_release_mode: \"auto\"");
    REQUIRE(LoadFailsWith(dir, "external_operator"));
}

TEST_CASE("Config: payload without a positive target radius rejected") {
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m4t", "badradius", "payloads.yaml",
                                   "target_radius_m: 3.0", "target_radius_m: 0.0");
    REQUIRE(LoadFailsWith(dir, "target_radius_m"));
}

TEST_CASE("Config: shipped profiles load with their drop kit") {
    REQUIRE(util::config::LoadAll(ConfigRoot() + "/profiles/m4t")
                .aircraft.release.kit == "czi_th2");
    REQUIRE(util::config::LoadAll(ConfigRoot() + "/profiles/m400")
                .aircraft.release.kit == "czi_th4");
}

TEST_CASE("Config: unknown release.kit rejected and lists the valid ids") {
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m4t", "badkit", "aircraft.yaml",
                                   "kit: \"czi_th2\"", "kit: \"no_such_kit\"");
    REQUIRE(LoadFailsWith(dir, "no_such_kit"));
    REQUIRE(LoadFailsWith(dir, "czi_ft4p"));  // a valid id appears in the message
}

TEST_CASE("Config: kit that does not fit the model is rejected, naming the ones that do") {
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m4t", "th4onm4t",
                                   "aircraft.yaml", "kit: \"czi_th2\"", "kit: \"czi_th4\"");
    REQUIRE(LoadFailsWith(dir, "does not fit"));
    REQUIRE(LoadFailsWith(dir, "jz_ad2"));  // the error names a kit that fits M4T

    const auto dir2 = MutateProfile(ConfigRoot() + "/profiles/m400", "ad2onm400",
                                    "aircraft.yaml", "kit: \"czi_th4\"", "kit: \"jz_ad2\"");
    REQUIRE(LoadFailsWith(dir2, "does not fit"));
}

TEST_CASE("Config: psdk_widget with jz_ad2 is rejected") {
    // jz_ad2 fits the M4T but lists only external_operator; psdk_widget is
    // additionally still an M400-only backend — either way it must not load.
    auto dir = MutateProfile(ConfigRoot() + "/profiles/m4t", "pw_ad2", "aircraft.yaml",
                             "kit: \"czi_th2\"", "kit: \"jz_ad2\"");
    dir = MutateProfile(dir.string(), "pw_ad2b", "aircraft.yaml",
                        "backend: \"external_operator\"", "backend: \"psdk_widget\"");
    REQUIRE(LoadFailsWith(dir, "psdk_widget"));
}

TEST_CASE("Config: psdk_widget + czi_th4 on M350_RTK is rejected (backend is M400-only)") {
    // czi_th4 lists M350_RTK as compatible and allows psdk_widget, but the
    // Widget Manager backend itself remains M400-only.
    auto dir = MutateProfile(ConfigRoot() + "/profiles/m400", "m350pw", "aircraft.yaml",
                             "model: \"M400\"", "model: \"M350_RTK\"");
    dir = MutateProfile(dir.string(), "m350pwb", "aircraft.yaml",
                        "backend: \"external_operator\"", "backend: \"psdk_widget\"");
    REQUIRE(LoadFailsWith(dir, "psdk_widget"));
}

TEST_CASE("Config: pwm_servo with an operator-actuated kit is rejected") {
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m4t", "pwm_th2",
                                   "aircraft.yaml", "backend: \"external_operator\"",
                                   "backend: \"pwm_servo\"");
    REQUIRE(LoadFailsWith(dir, "pwm_servo"));
    REQUIRE(LoadFailsWith(dir, "czi_th2"));
}

TEST_CASE("Config: payload over the kit's per-hook rating is rejected and names both") {
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m4t", "hooklimit",
                                   "payloads.yaml", "mass_kg: 0.080", "mass_kg: 0.600");
    REQUIRE(LoadFailsWith(dir, "med_pouch_80g"));
    REQUIRE(LoadFailsWith(dir, "czi_th2"));
}

TEST_CASE("Config: empty release.description is filled from the kit") {
    const auto dir = MutateProfile(
        ConfigRoot() + "/profiles/m4t", "kitdesc", "aircraft.yaml",
        "description: \"CZI TH2 (triggered by the aircraft auxiliary bottom light, "
        "operated in DJI Pilot 2)\"",
        "description: \"\"");
    const auto cfg = util::config::LoadAll(dir.string());
    REQUIRE(cfg.aircraft.release.description.find("CZI") != std::string::npos);
    REQUIRE(cfg.aircraft.release.description.find("TH2") != std::string::npos);
}

TEST_CASE("Config: shipped profiles carry the expected auth_chip setting") {
    const auto m4t = util::config::LoadAll(ConfigRoot() + "/profiles/m4t");
    REQUIRE(m4t.aircraft.auth_chip.enabled);
    REQUIRE(m4t.aircraft.auth_chip.i2c_device == "/dev/i2c-1");
    REQUIRE(m4t.aircraft.auth_chip.reset_gpio_line == 4);
    const auto m400 = util::config::LoadAll(ConfigRoot() + "/profiles/m400");
    REQUIRE(!m400.aircraft.auth_chip.enabled);
}

TEST_CASE("Config: auth_chip enabled on manifold3 is rejected") {
    const auto dir = MutateProfile(
        OverlayManifoldVariant(ConfigRoot() + "/profiles/m400", "m400chipbase")
            .string(),
        "m400chip", "aircraft.yaml", "enabled: false", "enabled: true");
    REQUIRE(LoadFailsWith(dir, "auth_chip"));
    REQUIRE(LoadFailsWith(dir, "anifold"));
}

TEST_CASE("Config: auth_chip enabled on the generic m400 build is rejected") {
    // the shipped m400 profile runs on a generic computer — on the M400 the
    // certified chip lives inside DJI's E-Port V2 coaxial cable.
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m400", "m400chipgen",
                                   "aircraft.yaml", "auth_chip:\n  enabled: false",
                                   "auth_chip:\n  enabled: true");
    REQUIRE(LoadFailsWith(dir, "auth_chip"));
    REQUIRE(LoadFailsWith(dir, "E-Port V2"));
}

TEST_CASE("Config: mount limit nets the kit weight against every payload") {
    // flotation_device_2_5kg at 2.9 kg + 0.32 kg kit = 3.22 > 3.0 limit
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m400", "mountlimit",
                                   "payloads.yaml", "mass_kg: 2.5", "mass_kg: 2.9");
    REQUIRE(LoadFailsWith(dir, "flotation_device_2_5kg"));
    REQUIRE(LoadFailsWith(dir, "mount_limit_kg"));

    // the same payload fits when the kit is screw-locked (6.0 kg limit)
    auto dir2 = MutateProfile(dir.string(), "mountlimit6", "aircraft.yaml",
                              "mount_limit_kg: 3.0", "mount_limit_kg: 6.0");
    const auto cfg = util::config::LoadAll(dir2.string());
    REQUIRE(cfg.aircraft.release.mount_limit_kg == 6.0);
}

TEST_CASE("Config: negative mount_limit_kg is rejected") {
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m400", "negmount",
                                   "aircraft.yaml", "mount_limit_kg: 3.0",
                                   "mount_limit_kg: -1.0");
    REQUIRE(LoadFailsWith(dir, "mount_limit_kg"));
}

TEST_CASE("Config: auth_chip enabled with an empty i2c_device is rejected") {
    const auto dir = MutateProfile(ConfigRoot() + "/profiles/m4t", "emptyi2c",
                                   "aircraft.yaml", "i2c_device: \"/dev/i2c-1\"",
                                   "i2c_device: \"\"");
    REQUIRE(LoadFailsWith(dir, "i2c_device"));
}
