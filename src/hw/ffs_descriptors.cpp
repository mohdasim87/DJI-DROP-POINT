// hw/ffs_descriptors.cpp — see header.
#include "ffs_descriptors.h"

namespace droppoint::hw {

namespace {

// FunctionFS blob magics (linux/usb/functionfs.h — written out byte by byte
// here so this file stays portable).
constexpr std::uint32_t kDescriptorsMagicV2 = 3;
constexpr std::uint32_t kStringsMagic = 2;
constexpr std::uint32_t kHasFsAndHsDesc = 0x1 | 0x2;  // HAS_FS_DESC | HAS_HS_DESC

void Le16(std::vector<std::uint8_t>& v, std::uint16_t x) {
    v.push_back(static_cast<std::uint8_t>(x & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
}

void Le32(std::vector<std::uint8_t>& v, std::uint32_t x) {
    v.push_back(static_cast<std::uint8_t>(x & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 16) & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 24) & 0xFF));
}

// One interface, two bulk endpoints (IN 0x81, OUT 0x02). `mtp` is the
// endpoints' wMaxPacketSize: 0 at full speed, 512 at high speed.
void AppendSpeedBlock(std::vector<std::uint8_t>& v, std::uint16_t mps) {
    // interface descriptor
    v.push_back(9);      // bLength
    v.push_back(4);      // bDescriptorType: INTERFACE
    v.push_back(0);      // bInterfaceNumber (kernel assigns)
    v.push_back(0);      // bAlternateSetting
    v.push_back(2);      // bNumEndpoints
    v.push_back(0xFF);   // bInterfaceClass: vendor specific
    v.push_back(0);      // bInterfaceSubClass
    v.push_back(0);      // bInterfaceProtocol
    v.push_back(1);      // iInterface: string index
    // endpoint descriptors
    for (const std::uint8_t addr : std::initializer_list<std::uint8_t>{0x81, 0x02}) {
        v.push_back(7);     // bLength
        v.push_back(5);     // bDescriptorType: ENDPOINT
        v.push_back(addr);  // bEndpointAddress
        v.push_back(2);     // bmAttributes: bulk
        Le16(v, mps);       // wMaxPacketSize
        v.push_back(0);     // bInterval
    }
}

}  // namespace

std::vector<std::uint8_t> BuildFfsDescriptors() {
    std::vector<std::uint8_t> v;
    v.reserve(66);
    Le32(v, kDescriptorsMagicV2);
    Le32(v, 66);                    // total length
    Le32(v, kHasFsAndHsDesc);
    Le32(v, 3);                     // fs_count: interface + 2 endpoints
    Le32(v, 3);                     // hs_count
    AppendSpeedBlock(v, 0);         // full speed
    AppendSpeedBlock(v, 0x0200);    // high speed
    return v;
}

std::vector<std::uint8_t> BuildFfsStrings(const std::string& name) {
    std::vector<std::uint8_t> v;
    v.reserve(20 + name.size());
    Le32(v, kStringsMagic);
    Le32(v, 0);                     // length, patched below
    Le32(v, 1);                     // str_count
    Le32(v, 1);                     // lang_count
    Le16(v, 0x0409);                // en-US
    for (const char c : name) v.push_back(static_cast<std::uint8_t>(c));
    v.push_back(0);                 // NUL-terminated, per the DJI reference
    const std::uint32_t len = static_cast<std::uint32_t>(v.size());
    v[4] = static_cast<std::uint8_t>(len & 0xFF);
    v[5] = static_cast<std::uint8_t>((len >> 8) & 0xFF);
    v[6] = static_cast<std::uint8_t>((len >> 16) & 0xFF);
    v[7] = static_cast<std::uint8_t>((len >> 24) & 0xFF);
    return v;
}

}  // namespace droppoint::hw
