cmake_minimum_required(VERSION 3.22)
project(plasma-video-wallpaper VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core DBus Gui OpenGL Qml Quick)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
    libavformat
    libavcodec
    libavutil
    libswscale
)

find_program(QSB_EXECUTABLE NAMES qsb-qt6 qsb HINTS /usr/lib64/qt6/bin REQUIRED)

set(SHADER_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_OUT_DIR}")

add_custom_command(
    OUTPUT "${SHADER_OUT_DIR}/yuv.vert.qsb"
    COMMAND "${QSB_EXECUTABLE}" --qt6 --batchable --glsl "100 es,120,150,300 es,330"
            -o "${SHADER_OUT_DIR}/yuv.vert.qsb"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/yuv.vert"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/yuv.vert"
    COMMENT "Compiling yuv.vert.qsb"
)

add_custom_command(
    OUTPUT "${SHADER_OUT_DIR}/yuv.frag.qsb"
    COMMAND "${QSB_EXECUTABLE}" --qt6 --glsl "100 es,120,150,300 es,330"
            -o "${SHADER_OUT_DIR}/yuv.frag.qsb"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/yuv.frag"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/yuv.frag"
    COMMENT "Compiling yuv.frag.qsb"
)

file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/shaders.qrc"
"<RCC>\n  <qresource prefix=\"/shaders\">\n    <file alias=\"yuv.vert.qsb\">shaders/yuv.vert.qsb</file>\n    <file alias=\"yuv.frag.qsb\">shaders/yuv.frag.qsb</file>\n  </qresource>\n</RCC>\n"
)

add_custom_target(compile_shaders DEPENDS
    "${SHADER_OUT_DIR}/yuv.vert.qsb"
    "${SHADER_OUT_DIR}/yuv.frag.qsb"
)

add_library(videowallpapernative MODULE
    src/plugin.h
    src/plugin.cpp
    src/decoder.h
    src/decoder.cpp
    src/videoitem.h
    src/videoitem.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/shaders.qrc"
)

add_dependencies(videowallpapernative compile_shaders)

set_target_properties(videowallpapernative PROPERTIES
    PREFIX "lib"
    OUTPUT_NAME "videowallpapernative"
)

target_link_libraries(videowallpapernative PRIVATE
    Qt6::Core
    Qt6::DBus
    Qt6::Gui
    Qt6::OpenGL
    Qt6::Qml
    Qt6::Quick
    PkgConfig::FFMPEG
)

target_compile_options(videowallpapernative PRIVATE -Wall -Wextra -O3)
