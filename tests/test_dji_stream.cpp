// tests/test_dji_stream.cpp
//
// DJI-H264 stream helpers: Annex-B NAL scanning, AUD append, send-chunk
// splitting, and SPS parsing. Always built — these helpers are pure C++.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "test_framework.h"

#include "sight/dji_stream.h"

namespace {

using droppoint::sight::Chunks;
using droppoint::sight::Nal;
using droppoint::sight::ParseSps;
using droppoint::sight::ScanNals;
using droppoint::sight::SpsInfo;
using droppoint::sight::WithAud;
using droppoint::sight::kAud;

void Require(bool cond, const char* what) {
    if (!cond) throw droppoint::test::Failure(what);
}

TEST_CASE("DjiStream: ScanNals finds NALs with 3- and 4-byte start codes") {
    const std::uint8_t buf[] = {
        0x00, 0x00, 0x00, 0x01, 0x67, 0x42, 0x00, 0x1F,  // 4-byte, SPS (type 7)
        0x00, 0x00, 0x01, 0x68, 0xCE, 0x06,              // 3-byte, PPS (type 8)
        0x00, 0x00, 0x01, 0x65, 0x88, 0x84, 0x00, 0x00,  // 3-byte, IDR (type 5)
        0x00, 0x00,                                      // trailing zeros
    };
    const auto nals = ScanNals(buf, sizeof(buf));
    Require(nals.size() == 3, "ScanNals count != 3");
    Require(nals[0].type == 7 && nals[1].type == 8 && nals[2].type == 5, "NAL types wrong");
    Require(buf[nals[0].offset] == 0x67 && nals[0].size == 4, "SAL offset/size wrong");
    Require(buf[nals[1].offset] == 0x68 && nals[1].size == 3, "PPS offset/size wrong");
    Require(buf[nals[2].offset] == 0x65 && nals[2].size == 3, "IDR trailing zeros kept");

    const auto empty = ScanNals(buf, 0);
    Require(empty.empty(), "empty input not empty");
    const std::uint8_t junk[] = {1, 2, 3, 4, 5};
    Require(ScanNals(junk, sizeof(junk)).empty(), "no start codes -> no NALs");
}

TEST_CASE("DjiStream: WithAud appends exactly the 6-byte AUD") {
    const std::vector<std::uint8_t> au{0x00, 0x00, 0x01, 0x65, 0x88};
    const auto out = WithAud(au);
    Require(out.size() == au.size() + kAud.size(), "WithAud size wrong");
    Require(std::memcmp(out.data() + au.size(), kAud.data(), kAud.size()) == 0,
            "AUD bytes wrong");
    Require(std::memcmp(out.data(), au.data(), au.size()) == 0, "AU bytes changed");
}

TEST_CASE("DjiStream: Chunks splits at 60000 bytes") {
    Require(Chunks(0).empty(), "Chunks(0) not empty");
    auto c = Chunks(60000);
    Require(c.size() == 1 && c[0].first == 0 && c[0].second == 60000, "Chunks(60000)");
    c = Chunks(60001);
    Require(c.size() == 2 && c[1].first == 60000 && c[1].second == 1, "Chunks(60001)");
    c = Chunks(150000);
    Require(c.size() == 3, "Chunks(150000) count");
    Require(c[0].second == 60000 && c[1].second == 60000 && c[2].second == 30000,
            "Chunks(150000) sizes");
}

// Minimal Exp-Golomb bit writer to synthesize a Baseline SPS in-test.
class BitWriter {
public:
    void Bits(std::uint32_t v, int n) {
        for (int i = n - 1; i >= 0; --i) Bit((v >> i) & 1);
    }
    void Ue(std::uint32_t v) {
        const std::uint32_t x = v + 1;
        int n = 0;
        for (std::uint32_t t = x; t; t >>= 1) ++n;
        for (int i = 0; i < n - 1; ++i) Bit(0);
        Bits(x, n);
    }
    void Se(std::int32_t v) { Ue(v <= 0 ? static_cast<std::uint32_t>(-v) * 2
                                        : static_cast<std::uint32_t>(v) * 2 - 1); }
    std::vector<std::uint8_t> Done() {  // rbsp_trailing_bits
        Bit(1);
        while (bits_ % 8) Bit(0);
        return bytes_;
    }

private:
    void Bit(int b) {
        if (bits_ % 8 == 0) bytes_.push_back(0);
        bytes_.back() = static_cast<std::uint8_t>((bytes_.back() << 1) | b);
        ++bits_;
    }
    std::vector<std::uint8_t> bytes_;
    int bits_ = 0;
};

// A Baseline SPS for 1280x720 with max_num_ref_frames=1, frame_mbs_only=1.
std::vector<std::uint8_t> MakeBaselineSps() {
    BitWriter w;
    w.Bits(66, 8);   // profile_idc
    w.Bits(0x40, 8); // constraint flags (set1)
    w.Bits(31, 8);   // level_idc = 3.1
    w.Ue(0);         // sps id
    w.Ue(0);         // log2_max_frame_num_minus4
    w.Ue(0);         // pic_order_cnt_type
    w.Ue(0);         // log2_max_pic_order_cnt_lsb_minus4
    w.Ue(1);         // max_num_ref_frames
    w.Bits(0, 1);    // gaps_in_frame_num
    w.Ue(79);        // pic_width_in_mbs_minus1  (1280/16 - 1)
    w.Ue(44);        // pic_height_in_map_units_minus1 (720/16 - 1)
    w.Bits(1, 1);    // frame_mbs_only_flag
    w.Bits(1, 1);    // direct_8x8_inference
    w.Bits(0, 1);    // frame_cropping
    w.Bits(0, 1);    // vui_parameters_present
    auto rbsp = w.Done();
    std::vector<std::uint8_t> nal{0x67};
    nal.insert(nal.end(), rbsp.begin(), rbsp.end());
    return nal;
}

TEST_CASE("DjiStream: ParseSps decodes a Baseline 1280x720 SPS") {
    const auto nal = MakeBaselineSps();
    const SpsInfo i = ParseSps(nal.data(), nal.size());
    Require(i.ok, "ParseSps not ok");
    Require(i.profile_idc == 66, "profile_idc != 66");
    Require(i.level_idc == 31, "level_idc != 31");
    Require(i.chroma_format_idc == 1, "chroma not 4:2:0");
    Require(i.frame_mbs_only, "frame_mbs_only false");
    Require(i.max_num_ref_frames == 1, "refs != 1");
    Require(i.width == 1280 && i.height == 720, "dimensions wrong");
    Require(i.constraint_set1, "constraint_set1 not parsed");
    // Same SPS without the header byte must parse identically.
    const SpsInfo i2 = ParseSps(nal.data() + 1, nal.size() - 1);
    Require(i2.ok && i2.width == 1280, "SPS without header byte failed");
    // Malformed input must not crash and must not report ok.
    const std::uint8_t bad[] = {0x67, 0x42};
    Require(!ParseSps(bad, sizeof(bad)).ok, "truncated SPS reported ok");
}

}  // namespace
