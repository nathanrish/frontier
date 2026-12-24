find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

add_executable(frontier_tests
    core_test.cpp
    engine_test.cpp
    gameplay_test.cpp
    graphics_test.cpp
    jobs_test.cpp
    physics_test.cpp
    skeleton_test.cpp
    world_test.cpp)
target_link_libraries(frontier_tests PRIVATE frontier_gameplay frontier_native GTest::gtest_main)
frontier_copy_sanitizer_runtime(frontier_tests)
gtest_discover_tests(frontier_tests DISCOVERY_MODE PRE_TEST)
