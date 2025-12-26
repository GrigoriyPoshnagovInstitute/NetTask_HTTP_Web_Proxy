cmake_minimum_required(VERSION 3.20)
project(HttpProxy)

set(CMAKE_CXX_STANDARD 17)

add_executable(HttpProxy main.cpp proxy.cpp proxy.h)

target_link_libraries(HttpProxy ws2_32)