find_package(EnTT CONFIG REQUIRED)

add_library(frontier_ecs INTERFACE)
target_include_directories(frontier_ecs INTERFACE include)
target_link_libraries(frontier_ecs INTERFACE frontier_core EnTT::EnTT)
