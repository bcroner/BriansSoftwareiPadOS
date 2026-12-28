cmake_minimum_required(VERSION 3.20)
project(BriansiPadOS VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(SDL2 REQUIRED)

set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/imgui")
set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer2.cpp
)

add_executable(briansiPadOS-sim
    src/main.cpp
    src/stage_manager.cpp
    src/stylus_engine.cpp
    src/dock_launcher.cpp
    src/plugin_loader.cpp
    ${IMGUI_SOURCES}
)

target_include_directories(briansiPadOS-sim PRIVATE
    include
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
)

target_link_libraries(briansiPadOS-sim PRIVATE SDL2::SDL2 ${CMAKE_DL_LIBS})

add_library(calculator_bsapp MODULE
    plugins/calculator/calculator_plugin.cpp
)
target_include_directories(calculator_bsapp PRIVATE include)
set_target_properties(calculator_bsapp PROPERTIES
    PREFIX ""
    OUTPUT_NAME "Calculator"
    SUFFIX ".bsapp"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
)
