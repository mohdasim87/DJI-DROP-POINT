# tools/ffs_init — FunctionFS ep0 writer for the USB-bulk gadget
# (scripts/droppoint-usb-gadget MODE=bulk). Linux only — skipped elsewhere.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(droppoint-ffs-init main.cpp)
    target_link_libraries(droppoint-ffs-init PRIVATE droppoint_hw)
    # keep the .deb glibc-only like the main binary
    target_link_options(droppoint-ffs-init PRIVATE -static-libstdc++ -static-libgcc)
endif()
