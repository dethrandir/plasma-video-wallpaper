cmake_minimum_required(VERSION 3.22)
project(plasma-video-wallpaper VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core DBus Gui Qml Quick)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
    libavformat
    libavcodec
    libavutil
    libswscale
)

add_library(videowallpapernative MODULE
    src/plugin.h
    src/plugin.cpp
    src/decoder.h
    src/decoder.cpp
    src/videoitem.h
    src/videoitem.cpp
)

set_target_properties(videowallpapernative PROPERTIES
    PREFIX "lib"
    OUTPUT_NAME "videowallpapernative"
)

target_link_libraries(videowallpapernative PRIVATE
    Qt6::Core
    Qt6::DBus
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    PkgConfig::FFMPEG
)

target_compile_options(videowallpapernative PRIVATE -Wall -Wextra)
