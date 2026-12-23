find_package(Threads REQUIRED)

add_library(frontier_jobs STATIC src/job_system.cpp)
target_include_directories(frontier_jobs PUBLIC include)
target_link_libraries(frontier_jobs PUBLIC frontier_core Threads::Threads)
