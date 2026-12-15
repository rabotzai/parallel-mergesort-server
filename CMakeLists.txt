cmake_minimum_required(VERSION 3.16)

project(PMSS VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

# Sorting library
add_library(pmss_sorting
    src/sorting/MergeSort.cpp
    src/sorting/ParallelMergeSort.cpp
)

target_include_directories(pmss_sorting PUBLIC include)

target_link_libraries(pmss_sorting PUBLIC Threads::Threads)

target_compile_options(pmss_sorting PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

# Main application
add_executable(pmss
    src/main.cpp
)

target_link_libraries(pmss PRIVATE pmss_sorting)

# Tests
enable_testing()

add_executable(pmss_tests
    tests/MergeSortTests.cpp
)

target_link_libraries(pmss_tests PRIVATE pmss_sorting)

add_test(NAME MergeSortTests COMMAND pmss_tests)


add_executable(pmss_parallel_tests
    tests/ParallelMergeSortTests.cpp
)

target_link_libraries(pmss_parallel_tests
    PRIVATE pmss_sorting
)

add_test(
    NAME ParallelMergeSortTests
    COMMAND pmss_parallel_tests
)