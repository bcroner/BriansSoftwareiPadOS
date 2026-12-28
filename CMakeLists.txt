cmake_minimum_required(VERSION 3.20)
project(BriansiPadOS VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(briansiPadOS-shell
    src/main.cpp
    src/stage_manager.cpp
    src/stylus_engine.cpp
    src/dock_launcher.cpp
)

target_include_directories(briansiPadOS-shell PRIVATE include)

if(APPLE)
    target_compile_definitions(briansiPadOS-shell PRIVATE BRIANS_IPADOS_HOST_MACOS=1)
elseif(UNIX)
    target_compile_definitions(briansiPadOS-shell PRIVATE BRIANS_IPADOS_HOST_LINUX=1)
endif()
