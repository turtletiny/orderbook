cmake_minimum_required(VERSION 3.20)
project(orderbook LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(orderbook src/main.cpp src/Orderbook.cpp)
target_compile_options(orderbook PRIVATE -Wall -Wextra)

add_custom_target(run COMMAND orderbook USES_TERMINAL)
