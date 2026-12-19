cmake_minimum_required(VERSION 3.20)
project(orderbook)

set(CMAKE_CXX_STANDARD 20)
include_directories(src)

add_executable(orderbook src/main.cpp src/Orderbook.cpp)
add_executable(tests tests/OrderbookTests.cpp src/Orderbook.cpp)
