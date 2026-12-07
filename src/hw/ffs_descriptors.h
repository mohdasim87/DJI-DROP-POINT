// hw/ffs_descriptors.h
//
// The FunctionFS descriptor and strings blobs a USB-bulk gadget function
// needs written to its ep0 (see scripts/droppoint-usb-gadget, MODE=bulk):
// one interface with a bulk IN (0x81) and a bulk OUT (0x02) endpoint at
// full speed and high speed, matching DJI's Raspberry Pi reference gadget
// (idProduct 0xF001, three such functions). Built byte by byte here —
// deliberately no <linux/usb/functionfs.h> so it stays portable and
// unit-testable on any OS.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace droppoint::hw {

// 66 bytes: FunctionFS v2 header (12) + counts (8) + full-speed block (23)
// + high-speed block (23).
std::vector<std::uint8_t> BuildFfsDescriptors();

// Strings blob: magic 2 header + lang 0x0409 + the name, NUL-terminated.
std::vector<std::uint8_t> BuildFfsStrings(const std::string& name = "DropPoint PSDK bulk");

}  // namespace droppoint::hw
