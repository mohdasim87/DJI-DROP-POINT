// tests/test_selftest_report.cpp
//
// The DJI-free self-test report builder: the no-link report must never
// crash on null/empty inputs, must mark link-only checks SKIP, must warn
// (not fail) on the shipped example credentials, and must pass on both
// shipped aircraft profiles the way a fresh .deb install would see them.
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "test_framework.h"

#include "hw/selftest_report.h"
#include "util/config.h"

namespace {

using droppoint::hw::BuildSelftestReport;
using droppoint::hw::SelftestFacts;
namespace config = droppoint::util::config;

std::string ConfigRoot() { return DROPPOINT_CONFIG_DIR; }

// A fully-populated no-link facts struct for a given config: the shape a
// fresh install produces (real credentials absent or still the example).
SelftestFacts NoLinkFacts(const config::Config& cfg) {
    SelftestFacts f;
    f.config = &cfg;
    f.link = false;
    f.widget_dir = "./data/widget";
    f.widget_dir_ok = true;
    return f;
}

TEST_CASE("SelftestReport: null and empty inputs do not crash") {
    SelftestFacts f;  // everything null/zero
    bool had_fail = true;
    const std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(!r.empty());
    REQUIRE(had_fail);  // config == nullptr is a FAIL line
}

TEST_CASE("SelftestReport: no-link marks link-only checks SKIP") {
    const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m4t");
    auto f = NoLinkFacts(cfg);
    f.credentials_parsed = true;
    f.credentials_placeholder = true;
    bool had_fail = false;
    const std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("[SKIP]") != std::string::npos);
    REQUIRE(!had_fail);
}

TEST_CASE("SelftestReport: example placeholder credentials are WARN not FAIL") {
    const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m4t");
    auto f = NoLinkFacts(cfg);
    f.credentials_parsed = true;
    f.credentials_placeholder = true;
    f.credentials_path = "/etc/droppoint/credentials.yaml";
    bool had_fail = false;
    const std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("example placeholders") != std::string::npos);
    REQUIRE(!had_fail);

    // Real (non-placeholder) credentials parse -> OK line, still no fail.
    f.credentials_placeholder = false;
    const std::string r2 = BuildSelftestReport(f, &had_fail);
    REQUIRE(r2.find("[OK] credentials file parsed") != std::string::npos);
    REQUIRE(!had_fail);
}

TEST_CASE("SelftestReport: missing or broken credentials FAIL") {
    const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m4t");
    auto f = NoLinkFacts(cfg);
    bool had_fail = false;
    std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("no credentials file found") != std::string::npos);
    REQUIRE(had_fail);

    had_fail = false;
    f.credentials_parse_error = true;
    f.credentials_path = "/etc/droppoint/credentials.yaml";
    r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("could not be parsed") != std::string::npos);
    REQUIRE(had_fail);
}

TEST_CASE("SelftestReport: weight margin nets out onboard equipment") {
    // m4t: max 0.200 kg - onboard 0.110 kg = 0.090 kg releasable budget, so
    // marker_light_40g -> 0.050 and med_pouch_80g -> 0.010, not 0.160/0.120.
    const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m4t");
    auto f = NoLinkFacts(cfg);
    f.credentials_parsed = true;
    bool had_fail = false;
    const std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(!had_fail);
    REQUIRE(r.find("'marker_light_40g' weight margin 0.050 kg") != std::string::npos);
    REQUIRE(r.find("'med_pouch_80g' weight margin 0.010 kg") != std::string::npos);
    REQUIRE(r.find("0.160") == std::string::npos);
}

TEST_CASE("SelftestReport: fresh-install shape passes on both profiles") {
    for (const char* profile : {"profiles/m4t", "profiles/m400"}) {
        const auto cfg = config::LoadAll(ConfigRoot() + "/" + profile);
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.credentials_placeholder = true;
        f.credentials_path = "/etc/droppoint/credentials.yaml";
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(!had_fail);
        REQUIRE(r.find("[SKIP]") != std::string::npos);
    }
}

TEST_CASE("SelftestReport: widget dir failure is FAIL") {
    const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m4t");
    auto f = NoLinkFacts(cfg);
    f.credentials_parsed = true;
    f.widget_dir_ok = false;
    bool had_fail = false;
    const std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("widget files could not be generated") != std::string::npos);
    REQUIRE(had_fail);
}

}  // namespace

namespace {

// Copies a shipped profile dir and overlays its variants/manifold3
// aircraft.yaml — mirrors OverlayManifoldVariant in
// test_config_profiles.cpp (kept file-local like there).
std::filesystem::path OverlayManifoldForReport(const std::string& src_dir,
                                               const std::string& case_name) {
    const std::filesystem::path dst =
        std::filesystem::temp_directory_path() / ("droppoint_str_" + case_name);
    std::filesystem::remove_all(dst);
    std::filesystem::create_directories(dst);
    for (const char* f : {"aircraft.yaml", "payloads.yaml", "lenses.yaml", "system.yaml"}) {
        std::filesystem::copy_file(std::filesystem::path(src_dir) / f, dst / f,
                                   std::filesystem::copy_options::overwrite_existing);
    }
    std::filesystem::copy_file(
        std::filesystem::path(src_dir) / "variants/manifold3/aircraft.yaml",
        dst / "aircraft.yaml", std::filesystem::copy_options::overwrite_existing);
    return dst;
}

// Minimal copy of the mutate-a-shipped-profile pattern from
// test_config_profiles.cpp (kept file-local like there).
std::filesystem::path MutateProfileForReport(const std::string& src_dir,
                                             const std::string& case_name,
                                             const std::string& from,
                                             const std::string& to) {
    const std::filesystem::path dst =
        std::filesystem::temp_directory_path() / ("droppoint_str_" + case_name);
    std::filesystem::remove_all(dst);
    std::filesystem::create_directories(dst);
    for (const char* f : {"aircraft.yaml", "payloads.yaml", "lenses.yaml", "system.yaml"}) {
        std::filesystem::copy_file(std::filesystem::path(src_dir) / f, dst / f,
                                   std::filesystem::copy_options::overwrite_existing);
    }
    const std::filesystem::path target = dst / "aircraft.yaml";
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

}  // namespace

TEST_CASE("SelftestReport: drop kit INFO line for both shipped profiles") {
    {
        const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m4t");
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(!had_fail);
        REQUIRE(r.find("[INFO] drop kit: CZI TH2 Throwing Hook (2 hook(s), 0.070 kg, "
                       "connects to none (light sensor") != std::string::npos);
    }
    {
        const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m400");
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(!had_fail);
        REQUIRE(r.find("[INFO] drop kit: CZI TH4 V3 Throwing Hook Drop System "
                       "(4 hook(s), 0.320 kg") != std::string::npos);
    }
}

TEST_CASE("SelftestReport: no-kit warns for operator backends but not pwm_servo") {
    // root config: pwm_servo backend, no kit — nothing extra expected
    {
        const auto cfg = config::LoadAll(ConfigRoot());
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("no release.kit set") == std::string::npos);
        REQUIRE(r.find("drop kit:") == std::string::npos);
    }
    // m4t with the kit line removed: external_operator backend -> WARN
    {
        const auto dir = MutateProfileForReport(ConfigRoot() + "/profiles/m4t",
                                                "nokit", "  kit: \"czi_th2\"\n", "");
        const auto cfg = config::LoadAll(dir.string());
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[WARN] no release.kit set") != std::string::npos);
        REQUIRE(!had_fail);
    }
}

TEST_CASE("SelftestReport: onboard equipment lighter than the kit warns") {
    // czi_th2 alone weighs 0.070 kg — claim only 0.010 of onboard equipment.
    const auto dir = MutateProfileForReport(ConfigRoot() + "/profiles/m4t",
                                            "lightequip", "onboard_equipment_kg: 0.110",
                                            "onboard_equipment_kg: 0.010");
    const auto cfg = config::LoadAll(dir.string());
    auto f = NoLinkFacts(cfg);
    f.credentials_parsed = true;
    bool had_fail = false;
    const std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("onboard_equipment_kg is less than the drop kit alone weighs") !=
            std::string::npos);
    REQUIRE(!had_fail);
}

TEST_CASE("SelftestReport: auth chip INFO line, missing nodes WARN without link") {
    const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m4t");
    auto f = NoLinkFacts(cfg);
    f.credentials_parsed = true;
    f.credentials_placeholder = true;
    bool had_fail = false;
    const std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("[INFO] SDK certified chip: enabled on /dev/i2c-1, reset "
                   "/dev/gpiochip0 line 4") != std::string::npos);
    REQUIRE(r.find("[WARN] SDK certified chip device nodes not present: /dev/i2c-1 and "
                   "/dev/gpiochip0") != std::string::npos);
    REQUIRE(!had_fail);
}

TEST_CASE("SelftestReport: auth chip nodes present -> no WARN; with link missing is FAIL") {
    const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m4t");
    auto f = NoLinkFacts(cfg);
    f.credentials_parsed = true;
    f.credentials_placeholder = true;
    f.auth_chip_i2c_node_present = true;
    f.auth_chip_gpio_node_present = true;
    bool had_fail = false;
    std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("SDK certified chip device nodes") == std::string::npos);

    f.auth_chip_i2c_node_present = false;
    f.link = true;
    r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("[FAIL] SDK certified chip device nodes missing") !=
            std::string::npos);
    REQUIRE(had_fail);
}

TEST_CASE("SelftestReport: chip not required for the m400 build") {
    const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m400");
    auto f = NoLinkFacts(cfg);
    f.credentials_parsed = true;
    f.credentials_placeholder = true;
    bool had_fail = false;
    const std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("[INFO] SDK certified chip: not required for this build") !=
            std::string::npos);
}

TEST_CASE("SelftestReport: companion computer line per platform") {
    {
        // shipped m400: the USB-bulk build — no tty in the link line
        const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m400");
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.usb_bulk_node_present = true;  // suppress the bulk-absent WARN
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[INFO] companion computer: generic Linux, aircraft link "
                       "only_usb_bulk (USB id 2ca3:f001)") != std::string::npos);
        REQUIRE(r.find("/dev/serial0") == std::string::npos);
        REQUIRE(!had_fail);
    }
    {
        // shipped m4t: UART plus the USB-bulk half
        const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m4t");
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.uart_node_present = true;
        f.usb_bulk_node_present = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[INFO] companion computer: generic Linux, aircraft link "
                       "uart_and_usb_bulk on /dev/ttyUSB0 (USB id 0403:6001) "
                       "+ USB bulk 2ca3:f001") != std::string::npos);
        REQUIRE(!had_fail);
    }
    {
        // UART-only (the developer default) keeps the tty line
        const auto cfg = config::LoadAll(ConfigRoot());
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.uart_node_present = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[INFO] companion computer: generic Linux, aircraft link "
                       "only_uart on /dev/serial0 (USB id 0403:6001)") !=
                std::string::npos);
        REQUIRE(!had_fail);
    }
    {
        const auto dir =
            OverlayManifoldForReport(ConfigRoot() + "/profiles/m400", "mani");
        const auto cfg = config::LoadAll(dir.string());
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[INFO] companion computer: DJI Manifold 3, aircraft link "
                       "only_usb_bulk") != std::string::npos);
    }
}

TEST_CASE("SelftestReport: sight video line on and off") {
    {
        const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m400");
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.usb_bulk_node_present = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[INFO] sight video: on, 1280x720 at 10 fps, 1500 kbit/s") !=
                std::string::npos);
    }
    {
        const auto cfg = config::LoadAll(ConfigRoot());
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.uart_node_present = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[INFO] sight video: off (text window only)") !=
                std::string::npos);
    }
}

TEST_CASE("SelftestReport: sight camera result lines need the link") {
    const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m400");
    {
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.link = true;
        f.model_matches = true;
        f.sight_camera_registered = 1;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[OK] sight camera registered") != std::string::npos);
    }
    {
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.link = true;
        f.model_matches = true;
        f.sight_camera_registered = 0;
        f.sight_error = "DjiPayloadCamera_Init failed (DJI error 0xE2)";
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[WARN] sight camera not started: DjiPayloadCamera_Init "
                       "failed (DJI error 0xE2)") != std::string::npos);
        REQUIRE(!had_fail);
    }
    {
        // not attempted (sight off) -> no camera line at all
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.link = true;
        f.model_matches = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("sight camera") == std::string::npos);
    }
}

TEST_CASE("SelftestReport: USB bulk node absent warns only without link") {
    const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m400");
    auto f = NoLinkFacts(cfg);
    f.credentials_parsed = true;
    bool had_fail = false;
    std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("[WARN] USB link device /dev/usb-ffs/bulk1/ep1 not present — "
                   "is droppoint-usb-gadget running?") != std::string::npos);
    REQUIRE(!had_fail);

    f.usb_bulk_node_present = true;
    r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("/dev/usb-ffs") == std::string::npos);

    f.usb_bulk_node_present = false;
    f.link = true;
    f.model_matches = true;
    r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("/dev/usb-ffs") == std::string::npos);
}

TEST_CASE("SelftestReport: uart device absent warns only without link") {
    auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m400");
    cfg.aircraft.psdk_link_mode = config::PsdkLinkMode::kOnlyUart;
    auto f = NoLinkFacts(cfg);
    f.credentials_parsed = true;
    bool had_fail = false;
    std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("[WARN] aircraft link device /dev/serial0 not present "
                   "(expected on the companion computer, not on this machine)") !=
            std::string::npos);
    REQUIRE(!had_fail);

    f.uart_node_present = true;
    r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("aircraft link device") == std::string::npos);

    f.uart_node_present = false;
    f.link = true;
    f.model_matches = true;
    r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("aircraft link device") == std::string::npos);
}

TEST_CASE("SelftestReport: kit mount limit line nets out the heaviest payload") {
    // m400: limit 3.0, kit czi_th4 0.320, heaviest payload 2.5 -> 0.180 kg.
    const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m400");
    auto f = NoLinkFacts(cfg);
    f.credentials_parsed = true;
    f.uart_node_present = true;
    bool had_fail = false;
    const std::string r = BuildSelftestReport(f, &had_fail);
    REQUIRE(r.find("[INFO] kit mount limit 3.000 kg covers the kit plus "
                   "everything on its hooks at once; heaviest single payload "
                   "leaves 0.180 kg") != std::string::npos);
}

TEST_CASE("SelftestReport: rangefinder wording per permission, with link") {
    {
        // generic build: camera management is not open to it — terrain only
        const auto cfg = config::LoadAll(ConfigRoot() + "/profiles/m400");
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.link = true;
        f.model_matches = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("laser rangefinder: not open to this computer on this "
                       "aircraft — target height comes from terrain data") !=
                std::string::npos);
        REQUIRE(r.find("not configured for this aircraft") == std::string::npos);
    }
    {
        // Manifold 3 without a rangefinder keeps the old wording
        const auto base =
            OverlayManifoldForReport(ConfigRoot() + "/profiles/m400", "rfbase");
        const auto dir = MutateProfileForReport(base.string(), "norf",
                                                "rangefinder_present: true",
                                                "rangefinder_present: false");
        const auto cfg = config::LoadAll(dir.string());
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.link = true;
        f.model_matches = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("laser rangefinder: not configured for this aircraft") !=
                std::string::npos);
    }
}

TEST_CASE("SelftestReport: Raspberry Pi 5 serial0 warning and board line") {
    auto base_cfg = config::LoadAll(ConfigRoot() + "/profiles/m400");
    // the shipped m400 profile is the USB-bulk build; the serial0 guidance
    // only matters on the only_uart fallback, which is what this checks
    base_cfg.aircraft.psdk_link_mode = config::PsdkLinkMode::kOnlyUart;
    {
        // Pi 5 left on /dev/serial0 -> board line + the ttyAMA0 WARN
        auto cfg = base_cfg;
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.uart_node_present = true;  // suppress the device-absent WARN
        f.board_model = "Raspberry Pi 5 Model B Rev 1.0";
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[INFO] board: Raspberry Pi 5 Model B Rev 1.0") !=
                std::string::npos);
        REQUIRE(r.find("[WARN] Raspberry Pi 5: /dev/serial0 is the debug "
                       "connector, not header pins 8 and 10 — set uart_device "
                       "to /dev/ttyAMA0 for the USB-to-TTL link") !=
                std::string::npos);
        REQUIRE(!had_fail);
    }
    {
        // Pi 5 already on /dev/ttyAMA0 -> board line, no WARN
        auto cfg = base_cfg;
        cfg.aircraft.uart_device = "/dev/ttyAMA0";
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.uart_node_present = true;
        f.board_model = "Raspberry Pi 5 Model B Rev 1.0";
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[INFO] board: Raspberry Pi 5 Model B Rev 1.0") !=
                std::string::npos);
        REQUIRE(r.find("Raspberry Pi 5: /dev/serial0") == std::string::npos);
        REQUIRE(!had_fail);
    }
    {
        // Pi 4 on /dev/serial0 is correct -> board line, no WARN
        auto cfg = base_cfg;
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.uart_node_present = true;
        f.board_model = "Raspberry Pi 4 Model B Rev 1.4";
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[INFO] board: Raspberry Pi 4 Model B Rev 1.4") !=
                std::string::npos);
        REQUIRE(r.find("Raspberry Pi 5: /dev/serial0") == std::string::npos);
        REQUIRE(!had_fail);
    }
    {
        // unknown board -> neither line
        auto cfg = base_cfg;
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.uart_node_present = true;
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[INFO] board:") == std::string::npos);
        REQUIRE(r.find("Raspberry Pi 5: /dev/serial0") == std::string::npos);
        REQUIRE(!had_fail);
    }
    {
        // Manifold 3 platform -> neither line even with a Pi 5 model string
        const auto dir =
            OverlayManifoldForReport(ConfigRoot() + "/profiles/m400", "pi5mani");
        const auto cfg = config::LoadAll(dir.string());
        auto f = NoLinkFacts(cfg);
        f.credentials_parsed = true;
        f.board_model = "Raspberry Pi 5 Model B Rev 1.0";
        bool had_fail = false;
        const std::string r = BuildSelftestReport(f, &had_fail);
        REQUIRE(r.find("[INFO] board:") == std::string::npos);
        REQUIRE(r.find("Raspberry Pi 5: /dev/serial0") == std::string::npos);
    }
}
