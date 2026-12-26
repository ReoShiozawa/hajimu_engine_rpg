cmake_minimum_required(VERSION 3.20)
project(engine_rpg C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# CI / コマンドラインから -DHAJIMU_INCLUDE_DIR=... で上書き可能
if(NOT HAJIMU_INCLUDE_DIR)
    if(EXISTS "${CMAKE_SOURCE_DIR}/../../jp/include/hajimu_plugin.h")
        set(HAJIMU_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/../../jp/include")
    elseif(EXISTS "/usr/local/include/hajimu/hajimu_plugin.h")
        set(HAJIMU_INCLUDE_DIR "/usr/local/include/hajimu")
    else()
        set(HAJIMU_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/include")
    endif()
endif()
message(STATUS "HAJIMU_INCLUDE_DIR = ${HAJIMU_INCLUDE_DIR}")

add_library(engine_rpg SHARED
    src/eng_db.c
    src/eng_battle.c
    src/eng_dialog.c
    src/eng_save.c
    src/eng_extra.c
    src/plugin.c
)

target_include_directories(engine_rpg PRIVATE
    ${HAJIMU_INCLUDE_DIR}
    ${CMAKE_SOURCE_DIR}/include
)

if(UNIX AND NOT APPLE)
    target_link_libraries(engine_rpg PRIVATE m)
endif()

set_target_properties(engine_rpg PROPERTIES
    OUTPUT_NAME "engine_rpg"
    SUFFIX ".hjp"
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

include(CTest)
if(BUILD_TESTING)
    add_executable(test_save_shop tests/test_save_shop.c src/eng_save.c src/eng_db.c src/eng_extra.c src/eng_battle.c)
    target_include_directories(test_save_shop PRIVATE include vendor)
    if(UNIX AND NOT APPLE)
        target_link_libraries(test_save_shop PRIVATE m dl pthread)
    endif()
    add_test(NAME test_save_shop COMMAND test_save_shop)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-home")
    set_tests_properties(test_save_shop PROPERTIES ENVIRONMENT "HOME=${CMAKE_CURRENT_BINARY_DIR}/test-home;HJP_TEST_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-home")
endif()
