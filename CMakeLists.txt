cmake_minimum_required(VERSION 3.15)

project(HavocAnim VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED True)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

find_package(PkgConfig REQUIRED)
find_package(LibXml2 REQUIRED)

pkg_check_modules(CAIROMM REQUIRED IMPORTED_TARGET cairomm-1.16)
pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)
pkg_check_modules(RSVG REQUIRED IMPORTED_TARGET librsvg-2.0)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
    libavcodec
    libavformat
    libavutil
    libswscale
    libswresample
    libavfilter
    libavdevice
)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")

add_executable(HavocAnim ${SOURCES})
target_link_libraries(HavocAnim PRIVATE
    LibXml2::LibXml2
    PkgConfig::CAIRO
    PkgConfig::RSVG
    PkgConfig::FFMPEG
    PkgConfig::CAIROMM
)

target_include_directories(HavocAnim PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")

target_compile_options(HavocAnim PRIVATE -Wall -Wextra -Wpedantic $<$<CONFIG:Debug>:-g> $<$<CONFIG:Debug>:-O0> $<$<CONFIG:Release>:-O3>)

add_custom_target(run COMMAND $<TARGET_FILE:HavocAnim> DEPENDS HavocAnim WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR} USES_TERMINAL)
