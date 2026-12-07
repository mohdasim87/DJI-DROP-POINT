// tools/ffs_init — the FunctionFS ep0 writer for the USB-bulk gadget.
//
// Linux only. For each /dev/usb-ffs/bulkN directory argument: open ep0,
// write the descriptor blob then the strings blob (hw/ffs_descriptors.*,
// the DJI Raspberry Pi reference layout), and keep the fd open forever —
// FunctionFS arms the function's descriptors only while ep0 lives. Once
// all functions are primed the gadget script binds the UDC; this process
// then just blocks until SIGTERM/SIGINT (the gadget's `stop` kills it).
//
//   droppoint-ffs-init /dev/usb-ffs/bulk1 /dev/usb-ffs/bulk2 /dev/usb-ffs/bulk3
//   droppoint-ffs-init --dump          (print the two blobs as hex; no devices)
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>

#include <fcntl.h>
#include <unistd.h>

#include "hw/ffs_descriptors.h"

namespace {

std::atomic<bool> g_running{true};
void OnSignal(int) { g_running = false; }

void DumpBlob(const char* title, const std::vector<std::uint8_t>& v) {
    std::printf("%s (%zu bytes):\n", title, v.size());
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (i % 16 == 0) std::printf("%04zx  ", i);
        std::printf("%02x ", v[i]);
        if (i % 16 == 15 || i + 1 == v.size()) std::printf("\n");
    }
}

bool WriteAll(int fd, const std::vector<std::uint8_t>& v) {
    std::size_t off = 0;
    while (off < v.size()) {
        const ssize_t n = ::write(fd, v.data() + off, v.size() - off);
        if (n <= 0) return false;
        off += static_cast<std::size_t>(n);
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc >= 2 && std::string(argv[1]) == "--dump") {
        DumpBlob("descriptors", droppoint::hw::BuildFfsDescriptors());
        DumpBlob("strings", droppoint::hw::BuildFfsStrings());
        return 0;
    }
    if (argc < 2) {
        std::fprintf(stderr,
                     "usage: %s <ffs dir> [<ffs dir>...] | --dump\n", argv[0]);
        return 2;
    }

    const auto desc = droppoint::hw::BuildFfsDescriptors();
    const auto strs = droppoint::hw::BuildFfsStrings();

    std::vector<int> fds;
    for (int i = 1; i < argc; ++i) {
        const std::string ep0 = std::string(argv[i]) + "/ep0";
        const int fd = ::open(ep0.c_str(), O_RDWR);
        if (fd < 0) {
            std::fprintf(stderr, "droppoint-ffs-init: cannot open %s\n", ep0.c_str());
            for (const int f : fds) ::close(f);
            return 1;
        }
        if (!WriteAll(fd, desc) || !WriteAll(fd, strs)) {
            std::fprintf(stderr, "droppoint-ffs-init: write failed on %s\n",
                         ep0.c_str());
            for (const int f : fds) ::close(f);
            ::close(fd);
            return 1;
        }
        fds.push_back(fd);
    }

    std::signal(SIGTERM, OnSignal);
    std::signal(SIGINT, OnSignal);
    while (g_running) ::pause();
    for (const int f : fds) ::close(f);
    return 0;
}
