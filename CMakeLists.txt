cmake_minimum_required(VERSION 3.16)

project(PMSS VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

# ========================================
# Sorting library
# ========================================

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

# ========================================
# Concurrency library
# ========================================

add_library(pmss_concurrency
    src/concurrency/ThreadPool.cpp
)

target_include_directories(pmss_concurrency PUBLIC include)

target_link_libraries(pmss_concurrency PUBLIC Threads::Threads)

target_compile_options(pmss_concurrency PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

# ========================================
# Tests
# ========================================

enable_testing()

# Sequential MergeSort tests

add_executable(pmss_tests
    tests/MergeSortTests.cpp
)

target_link_libraries(pmss_tests PRIVATE
    pmss_sorting
)

add_test(
    NAME MergeSortTests
    COMMAND pmss_tests
)

# Parallel MergeSort tests

add_executable(pmss_parallel_tests
    tests/ParallelMergeSortTests.cpp
)

target_link_libraries(pmss_parallel_tests PRIVATE
    pmss_sorting
)

add_test(
    NAME ParallelMergeSortTests
    COMMAND pmss_parallel_tests
)

add_executable(pmss_thread_pool_tests tests/ThreadPoolTests.cpp)
target_link_libraries(pmss_thread_pool_tests PRIVATE pmss_concurrency)
add_test(NAME ThreadPoolTests COMMAND pmss_thread_pool_tests)

add_executable(pmss_protocol_tests tests/ProtocolTests.cpp)
target_include_directories(pmss_protocol_tests PRIVATE include)
add_test(NAME ProtocolTests COMMAND pmss_protocol_tests)

set_tests_properties(MergeSortTests ParallelMergeSortTests
    ThreadPoolTests ProtocolTests PROPERTIES TIMEOUT 30)

# ========================================
# TCP Server
# ========================================

add_executable(pmss_server
    src/server/main.cpp
)

target_include_directories(pmss_server PRIVATE include)

target_link_libraries(pmss_server PRIVATE
    pmss_sorting
    pmss_concurrency
)

# ========================================
# TCP Client
# ========================================

add_executable(pmss_client
    src/client/main.cpp
)

target_include_directories(pmss_client PRIVATE include)

target_link_libraries(pmss_client PRIVATE
    Threads::Threads
)

# ========================================
# Performance Benchmark
# ========================================

add_executable(pmss_benchmark
    benchmarks/Benchmark.cpp
)

target_link_libraries(pmss_benchmark PRIVATE
    pmss_sorting
)

target_compile_options(pmss_benchmark PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

foreach(target pmss_tests pmss_parallel_tests pmss_thread_pool_tests
               pmss_protocol_tests pmss_server pmss_client)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
endforeach()
