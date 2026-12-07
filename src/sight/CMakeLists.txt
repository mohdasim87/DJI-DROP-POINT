# sight/ — the heading-up bombsight renderer. DJI-free like core/: pure
# C++17, no OS or DJI headers. Linked by app/ so the guidance loop can fill
# SightState and the sim runner can dump frames; a later stage feeds the
# same frames to the H.264 video-stream path.
add_library(droppoint_sight STATIC
    draw.cpp
    sight_renderer.cpp
    png_writer.cpp
    dji_stream.cpp
)
# sight_feed.h is header-only.
target_include_directories(droppoint_sight PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)
target_compile_features(droppoint_sight PUBLIC cxx_std_17)
target_link_libraries(droppoint_sight PUBLIC droppoint_core)

if(DROPPOINT_SIGHT_VIDEO)
    # Cisco openh264 (BSD-2-Clause), pinned to the v2.6.0 tag's commit.
    # No CMake build upstream: ExternalProject drives its Makefile and we
    # import the static library only.
    include(ExternalProject)
    find_program(OPENH264_MAKE NAMES mingw32-make make gmake REQUIRED)
    find_program(NASM_EXECUTABLE NAMES nasm)
    set(OPENH264_DIR ${CMAKE_BINARY_DIR}/openh264-ext)
    set(OPENH264_MAKE_ARGS "")
    if(MINGW)
        list(APPEND OPENH264_MAKE_ARGS OS=mingw_nt)
    endif()
    # nasm only exists on x86 builds; arm64 uses the default NEON path.
    if(NOT NASM_EXECUTABLE AND NOT CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64|ARM64")
        list(APPEND OPENH264_MAKE_ARGS USE_ASM=No)
    endif()
    ExternalProject_Add(openh264_ext
        GIT_REPOSITORY https://github.com/cisco/openh264.git
        GIT_TAG 652bdb7719f30b52b08e506645a7322ff1b2cc6f
        SOURCE_DIR ${OPENH264_DIR}
        CONFIGURE_COMMAND ""
        BUILD_IN_SOURCE TRUE
        BUILD_COMMAND ${OPENH264_MAKE} libraries ${OPENH264_MAKE_ARGS}
        INSTALL_COMMAND ""
        BUILD_BYPRODUCTS ${OPENH264_DIR}/libopenh264.a
    )
    add_library(openh264 STATIC IMPORTED GLOBAL)
    # glibc < 2.34 keeps pthread_create/sem_init in libpthread — without
    # Threads::Threads the link fails on e.g. ubuntu:20.04.
    find_package(Threads REQUIRED)
    set_target_properties(openh264 PROPERTIES
        IMPORTED_LOCATION ${OPENH264_DIR}/libopenh264.a
        INTERFACE_INCLUDE_DIRECTORIES ${OPENH264_DIR}/codec/api/wels
        INTERFACE_LINK_LIBRARIES "Threads::Threads;m"
    )
    add_dependencies(openh264 openh264_ext)
    # The imported dir doesn't exist at configure time — create it.
    file(MAKE_DIRECTORY ${OPENH264_DIR}/codec/api/wels)

    target_sources(droppoint_sight PRIVATE h264_encoder.cpp)
    target_link_libraries(droppoint_sight PUBLIC openh264)
    target_compile_definitions(droppoint_sight PUBLIC DROPPOINT_SIGHT_VIDEO=1)
endif()
