find_package(Jolt CONFIG REQUIRED)

add_library(frontier_physics STATIC src/physics_world.cpp)
target_include_directories(frontier_physics PUBLIC include)
target_link_libraries(frontier_physics PUBLIC frontier_core PRIVATE Jolt::Jolt)
