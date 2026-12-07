// sight/dji_stream.cpp
#include "dji_stream.h"

namespace droppoint::sight {

namespace {

// Returns the offset just past a start code beginning at i, or npos.
// Handles 0x000001 and 0x00000001.
std::size_t StartCodeEnd(const std::uint8_t* d, std::size_t n, std::size_t i) {
    if (i + 3 <= n && d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1) return i + 3;
    if (i + 4 <= n && d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 0 && d[i + 3] == 1) return i + 4;
    return n + 1;  // sentinel: not a start code
}

// Bit reader over RBSP with emulation-prevention (0x000003) removal on the fly.
class RbspReader {
public:
    RbspReader(const std::uint8_t* d, std::size_t n) : d_(d), n_(n) {}

    // Reads `count` bits (<=32); returns false past the end.
    bool Bits(int count, std::uint32_t* out) {
        std::uint32_t v = 0;
        for (int i = 0; i < count; ++i) {
            int b = 0;
            if (!Bit(&b)) return false;
            v = (v << 1) | static_cast<std::uint32_t>(b);
        }
        *out = v;
        return true;
    }

    bool Ue(std::uint32_t* out) {  // unsigned Exp-Golomb
        int zeros = 0;
        int b = 0;
        while (Bit(&b)) {
            if (b == 1) break;
            ++zeros;
            if (zeros > 31) return false;
        }
        if (zeros > 31) return false;
        std::uint32_t suffix = 0;
        if (zeros > 0 && !Bits(zeros, &suffix)) return false;
        *out = ((1u << zeros) - 1) + suffix;
        return true;
    }

    bool Se(std::int32_t* out) {  // signed Exp-Golomb
        std::uint32_t u = 0;
        if (!Ue(&u)) return false;
        *out = (u & 1) ? static_cast<std::int32_t>((u + 1) / 2)
                       : -static_cast<std::int32_t>(u / 2);
        return true;
    }

private:
    bool Bit(int* out) {
        // Skip emulation-prevention: after two zero bytes a 0x03 is dropped.
        for (;;) {
            if (byte_ >= n_) return false;
            if (zeros_ == 2 && d_[byte_] == 0x03) {
                ++byte_;
                zeros_ = 0;  // after the EPB, byte counting restarts
                continue;
            }
            const std::uint8_t cur = d_[byte_];
            const int bit = (cur >> (7 - bit_)) & 1;
            ++bit_;
            if (bit_ == 8) {
                bit_ = 0;
                ++byte_;
                zeros_ = (cur == 0) ? zeros_ + 1 : 0;
            }
            *out = bit;
            return true;
        }
    }

    const std::uint8_t* d_;
    std::size_t n_;
    std::size_t byte_ = 0;
    int bit_ = 0;
    int zeros_ = 0;
};

}  // namespace

std::vector<Nal> ScanNals(const std::uint8_t* data, std::size_t n) {
    std::vector<Nal> out;
    std::size_t i = 0;
    for (;;) {
        // Find the next start code.
        std::size_t sc = n;
        for (; i + 3 <= n; ++i) {
            if (data[i] == 0 && data[i + 1] == 0 &&
                (data[i + 2] == 1 || (i + 4 <= n && data[i + 2] == 0 && data[i + 3] == 1))) {
                sc = i;
                break;
            }
        }
        if (sc == n) break;
        const std::size_t nal_start = StartCodeEnd(data, n, sc);
        if (nal_start >= n) break;
        // Find the next start code to bound this NAL.
        std::size_t j = nal_start + 1;
        std::size_t nal_end = n;
        for (; j + 3 <= n; ++j) {
            if (data[j] == 0 && data[j + 1] == 0 &&
                (data[j + 2] == 1 || (j + 4 <= n && data[j + 2] == 0 && data[j + 3] == 1))) {
                nal_end = j;
                break;
            }
        }
        // Trim trailing zero bytes (they may be leading zeros of a 4-byte
        // start code or Annex-B trailing data).
        while (nal_end > nal_start && data[nal_end - 1] == 0) --nal_end;
        if (nal_end > nal_start) {
            out.push_back(Nal{data[nal_start] & 0x1F, nal_start, nal_end - nal_start});
        }
        i = nal_end;
    }
    return out;
}

std::vector<std::uint8_t> WithAud(const std::vector<std::uint8_t>& access_unit) {
    std::vector<std::uint8_t> out = access_unit;
    out.insert(out.end(), kAud.begin(), kAud.end());
    return out;
}

std::vector<std::pair<std::size_t, std::size_t>> Chunks(std::size_t total, std::size_t max_chunk) {
    std::vector<std::pair<std::size_t, std::size_t>> out;
    if (max_chunk == 0) return out;
    for (std::size_t off = 0; off < total; off += max_chunk) {
        out.emplace_back(off, (total - off) < max_chunk ? (total - off) : max_chunk);
    }
    return out;
}

SpsInfo ParseSps(const std::uint8_t* nal, std::size_t n) {
    SpsInfo info;
    if (n == 0) return info;
    // Skip the NAL header byte if this is a NAL (forbidden_zero + type 7).
    std::size_t i = 0;
    if ((nal[0] & 0x1F) == 7) i = 1;
    if (i + 3 > n) return info;

    RbspReader r(nal + i, n - i);
    std::uint32_t u = 0;
    std::int32_t se = 0;
    if (!r.Bits(8, &u)) return info;
    info.profile_idc = static_cast<int>(u);
    if (!r.Bits(8, &u)) return info;
    info.constraint_set1 = (u & 0x40) != 0;  // constraint_set1_flag
    if (!r.Bits(8, &u)) return info;
    info.level_idc = static_cast<int>(u);
    if (!r.Ue(&u)) return info;  // seq_parameter_set_id

    if (info.profile_idc == 100 || info.profile_idc == 110 || info.profile_idc == 122 ||
        info.profile_idc == 244 || info.profile_idc == 44 || info.profile_idc == 83 ||
        info.profile_idc == 86 || info.profile_idc == 118 || info.profile_idc == 128) {
        if (!r.Ue(&u)) return info;
        info.chroma_format_idc = static_cast<int>(u);
        if (info.chroma_format_idc == 3 && !r.Bits(1, &u)) return info;
        if (!r.Ue(&u) || !r.Ue(&u)) return info;  // bit_depth luma/chroma
        if (!r.Bits(1, &u)) return info;          // qpprime_y_zero_transform_bypass
        std::uint32_t scaling_present = 0;
        if (!r.Bits(1, &scaling_present)) return info;
        if (scaling_present) {
            const int count = info.chroma_format_idc != 3 ? 8 : 12;
            for (int m = 0; m < count; ++m) {
                std::uint32_t present = 0;
                if (!r.Bits(1, &present)) return info;
                if (!present) continue;
                const int size = m < 6 ? 16 : 64;
                std::int32_t last = 8, next = 8;
                for (int k = 0; k < size; ++k) {
                    if (next != 0) {
                        if (!r.Se(&se)) return info;
                        next = (last + se + 256) % 256;
                    }
                    last = (next == 0) ? last : next;
                }
            }
        }
    }

    if (!r.Ue(&u)) return info;  // log2_max_frame_num_minus4
    std::uint32_t poc_type = 0;
    if (!r.Ue(&poc_type)) return info;
    if (poc_type == 0) {
        if (!r.Ue(&u)) return info;  // log2_max_pic_order_cnt_lsb_minus4
    } else if (poc_type == 1) {
        if (!r.Bits(1, &u) || !r.Se(&se) || !r.Se(&se)) return info;
        std::uint32_t cycles = 0;
        if (!r.Ue(&cycles)) return info;
        for (std::uint32_t k = 0; k < cycles; ++k) {
            if (!r.Se(&se)) return info;
        }
    }
    if (!r.Ue(&u)) return info;
    info.max_num_ref_frames = static_cast<int>(u);
    if (!r.Bits(1, &u)) return info;  // gaps_in_frame_num_value_allowed
    std::uint32_t w_mbs = 0, h_map = 0;
    if (!r.Ue(&w_mbs) || !r.Ue(&h_map)) return info;
    std::uint32_t fmo = 0;
    if (!r.Bits(1, &fmo)) return info;
    info.frame_mbs_only = fmo != 0;
    if (!info.frame_mbs_only && !r.Bits(1, &u)) return info;  // mb_adaptive_frame_field
    if (!r.Bits(1, &u)) return info;                        // direct_8x8_inference

    int crop_l = 0, crop_r = 0, crop_t = 0, crop_b = 0;
    std::uint32_t cropping = 0;
    if (!r.Bits(1, &cropping)) return info;
    if (cropping) {
        std::uint32_t l, rt, t, b;
        if (!r.Ue(&l) || !r.Ue(&rt) || !r.Ue(&t) || !r.Ue(&b)) return info;
        crop_l = static_cast<int>(l);
        crop_r = static_cast<int>(rt);
        crop_t = static_cast<int>(t);
        crop_b = static_cast<int>(b);
    }

    // 4:2:0 cropping units: x = 2*sub_width_c (4), y = 2*sub_height_c*frame_adj
    const int crop_x = 2, crop_y = 2 * (info.frame_mbs_only ? 1 : 2);
    const int w = static_cast<int>((w_mbs + 1) * 16) - (crop_l + crop_r) * crop_x;
    const int h = static_cast<int>((h_map + 1) * 16) * (info.frame_mbs_only ? 1 : 2) -
                  (crop_t + crop_b) * crop_y;
    info.width = w;
    info.height = h;
    info.ok = true;
    return info;
}

}  // namespace droppoint::sight
