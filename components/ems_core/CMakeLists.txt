# ems_core: pure C. Builds as an ESP-IDF component and as a plain static library (host tests).
file(GLOB EMS_CORE_SRCS "${CMAKE_CURRENT_LIST_DIR}/src/*.c")

if(ESP_PLATFORM)
    idf_component_register(SRCS ${EMS_CORE_SRCS}
                           INCLUDE_DIRS include
                           REQUIRES json)
else()
    add_library(ems_core STATIC ${EMS_CORE_SRCS})
    target_include_directories(ems_core PUBLIC ${CMAKE_CURRENT_LIST_DIR}/include)
    target_link_libraries(ems_core PUBLIC cjson m)
endif()
