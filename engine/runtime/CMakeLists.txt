add_library(frontier_runtime STATIC src/engine.cpp src/telemetry_json.cpp)
target_include_directories(frontier_runtime PUBLIC include)
target_link_libraries(frontier_runtime
    PUBLIC frontier_core frontier_jobs frontier_platform frontier_graphics)
