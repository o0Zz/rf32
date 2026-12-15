file(GLOB_RECURSE srcs "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")

if(ESP_PLATFORM)
    idf_component_register(
        SRCS "${srcs}"
        INCLUDE_DIRS "src"
        REQUIRES driver esp_timer log esp_partition
    )
else()
    add_library(rf32 ${srcs})
    target_include_directories(rf32 PUBLIC "${CMAKE_CURRENT_LIST_DIR}/src")
endif()
