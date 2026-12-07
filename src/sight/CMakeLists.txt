# sight/ — the heading-up bombsight renderer. DJI-free like core/: pure
# C++17, no OS or DJI headers. Linked by app/ so the guidance loop can fill
# SightState and the sim runner can dump frames; a later stage feeds the
# same frames to the H.264 video-stream path.
add_library(droppoint_sight STATIC
    draw.cpp
    sight_renderer.cpp
    png_writer.cpp
)
target_include_directories(droppoint_sight PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)
target_compile_features(droppoint_sight PUBLIC cxx_std_17)
target_link_libraries(droppoint_sight PUBLIC droppoint_core)
