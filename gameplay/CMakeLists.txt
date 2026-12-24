add_library(frontier_gameplay STATIC
    src/avalanche.cpp
    src/climate.cpp
    src/collision.cpp
    src/creatures.cpp
    src/effects.cpp
    src/figure.cpp
    src/fly_camera.cpp
    src/game.cpp
    src/game_hunt.cpp
    src/gang.cpp
    src/gunfight.cpp
    src/gunplay.cpp
    src/high_camp.cpp
    src/horse.cpp
    src/models.cpp
    src/person.cpp
    src/player.cpp
    src/player_body.cpp
    src/posture.cpp
    src/prop_meshes.cpp
    src/quest.cpp
    src/rigs.cpp
    src/save.cpp
    src/scatter.cpp
    src/settlement.cpp
    src/sky.cpp
    src/terrain_chunk.cpp
    src/terrain_field.cpp
    src/tumble.cpp
    src/weather.cpp
    src/world_view.cpp
    src/wreckage.cpp)
target_include_directories(frontier_gameplay PUBLIC include)
target_link_libraries(frontier_gameplay PUBLIC frontier_runtime frontier_world frontier_ecs frontier_physics)
