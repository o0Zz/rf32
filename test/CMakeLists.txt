cmake_minimum_required(VERSION 3.16)
project(rf32_test CXX)

set(CMAKE_CXX_STANDARD 17)
add_subdirectory(.. rf32)

add_executable(test_rf32 test_main.cpp host_system.cpp test_sauter.cpp test_protocols.cpp test_hub.cpp test_settings.cpp test_cc1101.cpp test_io.cpp test_json.cpp test_th71221.cpp test_rfxtrx.cpp test_rfm69.cpp test_capabilities.cpp test_home_assistant.cpp)
target_link_libraries(test_rf32 rf32)

enable_testing()
add_test(NAME rf32 COMMAND test_rf32)
