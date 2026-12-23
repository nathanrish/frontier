find_package(glm CONFIG REQUIRED)

add_library(frontier_core STATIC
    src/clock.cpp
    src/config.cpp
    src/error.cpp
    src/log.cpp
    src/memory.cpp
    src/telemetry.cpp)
target_include_directories(frontier_core PUBLIC include)
target_link_libraries(frontier_core PUBLIC frontier_options glm::glm)
target_compile_definitions(frontier_core PUBLIC GLM_FORCE_DEPTH_ZERO_TO_ONE)
