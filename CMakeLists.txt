file(GLOB_RECURSE srcs "src/*.cpp")

if(ESP_PLATFORM)
    idf_component_register(
        SRCS "${srcs}"
        INCLUDE_DIRS "src"
        REQUIRES driver esp_timer log
    )
else()
    add_library(heater_lib ${srcs})
    target_include_directories(heater_lib PUBLIC "${CMAKE_CURRENT_LIST_DIR}/src")
endif()
