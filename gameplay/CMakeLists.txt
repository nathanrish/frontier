add_library(frontier_gameplay STATIC
    src/fly_camera.cpp
    src/game.cpp
    src/prop_meshes.cpp
    src/scatter.cpp
    src/sky.cpp
    src/terrain_chunk.cpp
    src/terrain_field.cpp
    src/world_view.cpp)
target_include_directories(frontier_gameplay PUBLIC include)
target_link_libraries(frontier_gameplay PUBLIC frontier_runtime frontier_world)
