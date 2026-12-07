// sight/dji_stream.h
//
// DJI-H264 stream helpers: Annex-B NAL scanning, the trailing access-unit
// delimiter DJI requires after every frame, the 60000-byte send-chunk
// splitting, and enough SPS parsing to prove a stream is within DJI's
// limits. Pure C++ — built on every platform including MSVC.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace droppoint::sight {

// DJI requires this exact 6-byte AUD after every frame (at the END of the
// access unit, never between SPS/PPS and the slice).
inline constexpr std::array<std::uint8_t, 6> kAud = {0, 0, 0, 1, 0x09, 0x10};

// One NAL unit found in an Annex-B stream: offset/size cover the NAL
// payload INCLUDING the single header byte (not the start code).
struct Nal {
    int type = 0;
    std::size_t offset = 0;
    std::size_t size = 0;
};

std::vector<Nal> ScanNals(const std::uint8_t* data, std::size_t n);
std::vector<std::uint8_t> WithAud(const std::vector<std::uint8_t>& access_unit);
std::vector<std::pair<std::size_t, std::size_t>> Chunks(std::size_t total,
                                                        std::size_t max_chunk = 60000);

// Parsed fields from an SPS NAL (payload including the header byte, or
// excluding it — both accepted). Baseline/Main layout is handled fully;
// High-profile extras (chroma_format_idc, scaling matrices, cropping) are
// skipped where they appear. `ok` is false on malformed input.
struct SpsInfo {
    int profile_idc = 0;
    int level_idc = 0;
    int chroma_format_idc = 1;
    int max_num_ref_frames = 0;
    int width = 0;
    int height = 0;
    bool frame_mbs_only = false;
    bool constraint_set1 = false;
    bool ok = false;
};

SpsInfo ParseSps(const std::uint8_t* nal, std::size_t n);

}  // namespace droppoint::sight
