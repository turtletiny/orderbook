cmake_minimum_required(VERSION 3.20)
project(orderbook CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra)
include_directories(src)

add_library(book STATIC src/Orderbook.cpp)
add_library(baseline STATIC bench/baseline/BaselineOrderbook.cpp)
target_include_directories(baseline PUBLIC bench/baseline)

add_executable(orderbook src/main.cpp)
target_link_libraries(orderbook book)

add_executable(tests tests/OrderbookTests.cpp)
target_link_libraries(tests book baseline)

add_executable(benchmarks bench/OrderbookBenchmarks.cpp)
target_link_libraries(benchmarks book baseline)

enable_testing()
add_test(NAME tests COMMAND tests)
