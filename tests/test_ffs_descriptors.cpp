// tests/test_ffs_descriptors.cpp
//
// The FunctionFS blobs written to each bulk function's ep0 by
// droppoint-ffs-init: assert the exact DJI-reference layout (v2 header,
// counts, FS/HS endpoint blocks, strings blob) byte for byte.
#include <cstdint>
#include <string>
#include <vector>

#include "test_framework.h"

#include "hw/ffs_descriptors.h"

namespace {

using droppoint::hw::BuildFfsDescriptors;
using droppoint::hw::BuildFfsStrings;

std::uint32_t Le32At(const std::vector<std::uint8_t>& v, std::size_t i) {
    return static_cast<std::uint32_t>(v[i]) |
           (static_cast<std::uint32_t>(v[i + 1]) << 8) |
           (static_cast<std::uint32_t>(v[i + 2]) << 16) |
           (static_cast<std::uint32_t>(v[i + 3]) << 24);
}

std::uint16_t Le16At(const std::vector<std::uint8_t>& v, std::size_t i) {
    return static_cast<std::uint16_t>(v[i] | (v[i + 1] << 8));
}

TEST_CASE("ffs descriptors: 66-byte v2 blob with FS+HS blocks") {
    const auto d = BuildFfsDescriptors();
    REQUIRE(d.size() == 66);
    REQUIRE(Le32At(d, 0) == 3);    // FUNCTIONFS_DESCRIPTORS_MAGIC_V2
    REQUIRE(Le32At(d, 4) == 66);   // length
    REQUIRE(Le32At(d, 8) == 3);    // HAS_FS_DESC | HAS_HS_DESC
    REQUIRE(Le32At(d, 12) == 3);   // fs_count: interface + 2 endpoints
    REQUIRE(Le32At(d, 16) == 3);   // hs_count

    // Full-speed block at offset 20: interface descriptor.
    REQUIRE(d[20] == 9);      // bLength
    REQUIRE(d[21] == 4);      // INTERFACE
    REQUIRE(d[24] == 2);      // bNumEndpoints
    REQUIRE(d[25] == 0xFF);   // bInterfaceClass vendor specific
    REQUIRE(d[28] == 1);      // iInterface
    // FS endpoints: 0x81 IN / 0x02 OUT, bulk, wMaxPacketSize 0.
    REQUIRE(d[29] == 7);
    REQUIRE(d[30] == 5);
    REQUIRE(d[31] == 0x81);
    REQUIRE(d[32] == 2);
    REQUIRE(Le16At(d, 33) == 0);
    REQUIRE(d[36] == 7);
    REQUIRE(d[38] == 0x02);
    REQUIRE(d[39] == 2);
    REQUIRE(Le16At(d, 40) == 0);

    // High-speed block at offset 43: same, wMaxPacketSize 512.
    REQUIRE(d[43] == 9);
    REQUIRE(d[44] == 4);
    REQUIRE(d[48] == 0xFF);
    REQUIRE(d[52] == 7);
    REQUIRE(d[54] == 0x81);
    REQUIRE(Le16At(d, 56) == 512);
    REQUIRE(d[59] == 7);
    REQUIRE(d[61] == 0x02);
    REQUIRE(Le16At(d, 63) == 512);
}

TEST_CASE("ffs strings: magic 2, lang 0x0409, NUL-terminated name") {
    const auto s = BuildFfsStrings("DropPoint PSDK bulk");
    REQUIRE(Le32At(s, 0) == 2);                  // FUNCTIONFS_STRINGS_MAGIC
    REQUIRE(Le32At(s, 4) == s.size());           // length field = blob size
    REQUIRE(Le32At(s, 8) == 1);                  // str_count
    REQUIRE(Le32At(s, 12) == 1);                 // lang_count
    REQUIRE(Le16At(s, 16) == 0x0409);            // en-US
    const std::string name(reinterpret_cast<const char*>(s.data() + 18),
                           s.size() - 19);
    REQUIRE(name == "DropPoint PSDK bulk");
    REQUIRE(s.back() == 0);                      // NUL terminator

    // an explicit name lands in the blob too
    const auto s2 = BuildFfsStrings("x");
    REQUIRE(Le32At(s2, 4) == s2.size());
    REQUIRE(s2.size() == 18 + 1 + 1);
    REQUIRE(s2.back() == 0);
}

}  // namespace
