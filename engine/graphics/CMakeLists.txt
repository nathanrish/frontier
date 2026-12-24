# Shaders are embedded at configure time, so the runtime has no shader files to fetch. Each entry
# names a constant and the files joined to make it.
set(FRONTIER_SHADERS
    "kTerrain=common,lighting,scans,terrain"
    "kMesh=common,lighting,scans,mesh,mesh_shading"
    "kShadow=common,mesh"
    "kShadowCutout=common,mesh,shadow_cutout"
    "kSkinned=common,lighting,scans,mesh,mesh_shading,skin,skin_shading"
    "kShadowSkinned=common,mesh,skin"
    "kSky=common,sky"
    "kWater=common,lighting,water"
    "kSmoke=common,lighting,smoke"
    "kLight=common,lighting,screen,light_probe"
    "kLightBlur=common,screen,light_blur"
    "kCompose=common,screen,compose"
    "kBloom=bloom"
    "kPost=post")
set(generated "#pragma once\n\n#include <string_view>\n\nnamespace frontier::shaders {\n")
foreach(entry IN LISTS FRONTIER_SHADERS)
    string(REPLACE "=" ";" pair "${entry}")
    list(GET pair 0 name)
    list(GET pair 1 parts)
    string(REPLACE "," ";" parts "${parts}")
    string(APPEND generated "\ninline constexpr std::string_view ${name} =")
    foreach(part IN LISTS parts)
        set(path ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${part}.wgsl)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${path})
        file(READ ${path} text)
        string(APPEND generated "\n    R\"WGSL(${text})WGSL\"")
    endforeach()
    string(APPEND generated ";\n")
endforeach()
string(APPEND generated "\n} // namespace frontier::shaders\n")
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/frontier_shaders.h
     CONTENT "${generated}" @ONLY)

add_library(frontier_graphics STATIC
    src/camera.cpp
    src/culling.cpp
    src/mesh.cpp
    src/null_device.cpp
    src/quality.cpp
    src/renderer.cpp
    src/skeleton.cpp)
target_include_directories(frontier_graphics
    PUBLIC include
    PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(frontier_graphics PUBLIC frontier_core frontier_platform)
