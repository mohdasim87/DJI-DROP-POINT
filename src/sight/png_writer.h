// sight/png_writer.h
//
// Dependency-free PNG writer for I420 frames: converts to RGB888 and emits
// a valid PNG using a zlib stream of stored (uncompressed) blocks with
// correct CRC32 and Adler-32.
#pragma once

#include <string>

#include "frame.h"

namespace droppoint::sight {

// Writes `f` as an RGB PNG to `path`. Returns false (and sets *err when
// given) on I/O failure.
bool WritePng(const Frame& f, const std::string& path, std::string* err = nullptr);

// Same, to memory — the tests verify the bytes without touching disk.
std::vector<std::uint8_t> EncodePng(const Frame& f);

}  // namespace droppoint::sight
