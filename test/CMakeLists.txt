cmake_minimum_required(VERSION 3.16)
project(heater_lib_test CXX)

set(CMAKE_CXX_STANDARD 17)
add_subdirectory(.. heater_lib)

add_executable(test_sauter test_sauter.cpp)
target_link_libraries(test_sauter heater_lib)
