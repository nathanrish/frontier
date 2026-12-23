# Shaders are embedded at configure time, so the runtime has no shader files to fetch.
set(FRONTIER_SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${FRONTIER_SHADER_DIR}/lit.wgsl)
file(READ ${FRONTIER_SHADER_DIR}/lit.wgsl FRONTIER_LIT_WGSL)
configure_file(src/frontier_shaders.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/frontier_shaders.h
               @ONLY)

add_library(frontier_graphics STATIC
    src/camera.cpp
    src/mesh.cpp
    src/null_device.cpp
    src/renderer.cpp)
target_include_directories(frontier_graphics
    PUBLIC include
    PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(frontier_graphics PUBLIC frontier_core frontier_platform)
