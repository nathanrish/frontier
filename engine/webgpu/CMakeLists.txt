add_library(frontier_webgpu STATIC src/webgpu_device.cpp)
target_include_directories(frontier_webgpu PUBLIC include)
target_link_libraries(frontier_webgpu PUBLIC frontier_graphics)

# Dawn's WebGPU bindings, pinned in toolchain.json. webgpu.h stays private to this module.
set(FRONTIER_WEBGPU_PORT
    ${PROJECT_SOURCE_DIR}/.toolchain/emdawnwebgpu_pkg/emdawnwebgpu.port.py)
target_compile_options(frontier_webgpu PRIVATE --use-port=${FRONTIER_WEBGPU_PORT})
target_link_options(frontier_webgpu INTERFACE --use-port=${FRONTIER_WEBGPU_PORT})
