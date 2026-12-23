cmake_minimum_required(VERSION 3.25)

project(FRONTIER VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

option(FRONTIER_BUILD_TESTS "Build native unit tests" ON)
option(FRONTIER_BUILD_BROWSER "Build the browser runtime" OFF)
option(FRONTIER_BUILD_NATIVE "Build the native runtime" ON)
option(FRONTIER_WASM_THREADS "Use WASM threads; needs a cross-origin isolated page" ON)
set(FRONTIER_SANITIZE "" CACHE STRING "Native sanitizers, for example address,undefined")

include(cmake/FrontierOptions.cmake)

if(FRONTIER_BUILD_TESTS)
    enable_testing()
endif()

add_subdirectory(engine)
add_subdirectory(gameplay)
add_subdirectory(apps)

if(FRONTIER_BUILD_TESTS AND FRONTIER_BUILD_NATIVE)
    add_subdirectory(tests/unit)
endif()
