// sight/png_writer.cpp
#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS  // fopen is fine here; matches the rest of the codebase
#endif
#include "png_writer.h"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace droppoint::sight {

namespace {

std::uint32_t Crc32(const std::uint8_t* data, std::size_t len) {
    static std::uint32_t table[256];
    static bool built = false;
    if (!built) {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        built = true;
    }
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

std::uint32_t Adler32(const std::uint8_t* data, std::size_t len) {
    std::uint32_t a = 1, b = 0;
    for (std::size_t i = 0; i < len; ++i) {
        a = (a + data[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

void PutU32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v >> 24));
    out.push_back(static_cast<std::uint8_t>(v >> 16));
    out.push_back(static_cast<std::uint8_t>(v >> 8));
    out.push_back(static_cast<std::uint8_t>(v));
}

void Chunk(std::vector<std::uint8_t>& out, const char type[4], const std::vector<std::uint8_t>& data) {
    PutU32(out, static_cast<std::uint32_t>(data.size()));
    const std::size_t crc_start = out.size();
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(type[i]));
    out.insert(out.end(), data.begin(), data.end());
    PutU32(out, Crc32(out.data() + crc_start, out.size() - crc_start));
}

// I420 -> RGB888, BT.601 full-range.
std::vector<std::uint8_t> ToRgb(const Frame& f) {
    std::vector<std::uint8_t> rgb(static_cast<std::size_t>(f.width) * f.height * 3);
    const int cw = f.width / 2;
    for (int y = 0; y < f.height; ++y) {
        for (int x = 0; x < f.width; ++x) {
            const double yy = f.y[static_cast<std::size_t>(y) * f.width + x];
            const double uu = f.u[static_cast<std::size_t>(y / 2) * cw + x / 2] - 128.0;
            const double vv = f.v[static_cast<std::size_t>(y / 2) * cw + x / 2] - 128.0;
            const auto cl = [](double v) {
                return static_cast<std::uint8_t>(v < 0.0 ? 0 : v > 255.0 ? 255 : v + 0.5);
            };
            const std::size_t i = (static_cast<std::size_t>(y) * f.width + x) * 3;
            rgb[i] = cl(yy + 1.402 * vv);
            rgb[i + 1] = cl(yy - 0.344136 * uu - 0.714136 * vv);
            rgb[i + 2] = cl(yy + 1.772 * uu);
        }
    }
    return rgb;
}

}  // namespace

std::vector<std::uint8_t> EncodePng(const Frame& f) {
    // Raw image: each row preceded by filter byte 0 (none).
    const std::vector<std::uint8_t> rgb = ToRgb(f);
    const std::size_t row_bytes = static_cast<std::size_t>(f.width) * 3;
    std::vector<std::uint8_t> raw;
    raw.reserve((row_bytes + 1) * f.height);
    for (int y = 0; y < f.height; ++y) {
        raw.push_back(0);
        raw.insert(raw.end(), rgb.begin() + static_cast<std::size_t>(y) * row_bytes,
                   rgb.begin() + static_cast<std::size_t>(y + 1) * row_bytes);
    }

    // zlib stream: CMF/FLG 0x78 0x01, stored blocks, Adler-32 trailer.
    std::vector<std::uint8_t> z;
    z.push_back(0x78);
    z.push_back(0x01);
    std::size_t pos = 0;
    while (pos < raw.size() || raw.empty()) {
        const std::size_t n = std::min<std::size_t>(65535, raw.size() - pos);
        const bool last = pos + n >= raw.size();
        z.push_back(last ? 0x01 : 0x00);
        z.push_back(static_cast<std::uint8_t>(n));
        z.push_back(static_cast<std::uint8_t>(n >> 8));
        const std::uint16_t nn = static_cast<std::uint16_t>(~n);
        z.push_back(static_cast<std::uint8_t>(nn));
        z.push_back(static_cast<std::uint8_t>(nn >> 8));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
        if (raw.empty() || last) break;
    }
    PutU32(z, Adler32(raw.data(), raw.size()));

    std::vector<std::uint8_t> png;
    const std::uint8_t sig[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    png.insert(png.end(), sig, sig + 8);

    std::vector<std::uint8_t> ihdr;
    PutU32(ihdr, static_cast<std::uint32_t>(f.width));
    PutU32(ihdr, static_cast<std::uint32_t>(f.height));
    ihdr.push_back(8);  // bit depth
    ihdr.push_back(2);  // colour type RGB
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    Chunk(png, "IHDR", ihdr);
    Chunk(png, "IDAT", z);
    Chunk(png, "IEND", {});
    return png;
}

bool WritePng(const Frame& f, const std::string& path, std::string* err) {
    const std::vector<std::uint8_t> png = EncodePng(f);
    FILE* fp = std::fopen(path.c_str(), "wb");
    if (!fp) {
        if (err) *err = "cannot open " + path;
        return false;
    }
    const bool ok = std::fwrite(png.data(), 1, png.size(), fp) == png.size();
    std::fclose(fp);
    if (!ok && err) *err = "write failed: " + path;
    return ok;
}

}  // namespace droppoint::sight
