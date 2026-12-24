find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

add_executable(frontier_tests
    action_test.cpp
    core_test.cpp
    engine_test.cpp
    gameplay_test.cpp
    graphics_test.cpp
    horse_test.cpp
    jobs_test.cpp
    person_test.cpp
    physics_test.cpp
    player_body_test.cpp
    skeleton_test.cpp
    world_test.cpp)
target_link_libraries(frontier_tests PRIVATE frontier_gameplay frontier_native GTest::gtest_main)
target_compile_definitions(frontier_tests PRIVATE FRONTIER_ASSETS="${PROJECT_SOURCE_DIR}/assets")
frontier_copy_sanitizer_runtime(frontier_tests)
gtest_discover_tests(frontier_tests DISCOVERY_MODE PRE_TEST)
