cmake_minimum_required(VERSION 3.20)
project(BriansiPadOS VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
option(BSIPADOS_SANITIZE "Build with address and undefined-behavior checks" OFF)
option(BSIPADOS_BUILD_TESTS "Build the tests" ON)
if(BSIPADOS_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

find_package(SDL2 REQUIRED)
find_package(Threads REQUIRED)

# --- BriansSoftwareNet (submodule) ---
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/deps/BriansSoftwareNet/src/bs_net.c")
    message(FATAL_ERROR "deps/BriansSoftwareNet is empty. Run: git submodule update --init")
endif()

# --- Dear ImGui: a local copy in ThirdParty/imgui if there is one, else this exact
# revision. It matches the one BriansSoftwareiOS vendors, which its plugins need. ---
set(IMGUI_COMMIT 34e18a4b854a19f7fe8bb4e1185d3e332ab0950f)
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/imgui")
if(NOT EXISTS "${IMGUI_DIR}/imgui.cpp")
    include(FetchContent)
    if(POLICY CMP0169)
        cmake_policy(SET CMP0169 OLD)
    endif()
    FetchContent_Declare(imgui_source URL "https://github.com/ocornut/imgui/archive/${IMGUI_COMMIT}.tar.gz"
        URL_HASH SHA256=4deb50909fb742c85d6fb268de070490d2d8f02ef1d50c31fef34ca09f20d543)
    FetchContent_GetProperties(imgui_source)
    if(NOT imgui_source_POPULATED)
        FetchContent_Populate(imgui_source)
    endif()
    set(IMGUI_DIR "${imgui_source_SOURCE_DIR}")
endif()

# Shared, so plugins that draw with ImGui use the shell's copy.
add_library(imgui SHARED
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer2.cpp
    ${IMGUI_DIR}/backends/imgui_impl_null.cpp
)
target_include_directories(imgui SYSTEM PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL2::SDL2)

add_custom_command(
    OUTPUT "${CMAKE_BINARY_DIR}/generated/roboto_medium.inc"
    COMMAND ${CMAKE_COMMAND} "-DINPUT=${IMGUI_DIR}/misc/fonts/Roboto-Medium.ttf" "-DOUTPUT=${CMAKE_BINARY_DIR}/generated/roboto_medium.inc"
            -DNAME=kRobotoMedium -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake"
    DEPENDS "${IMGUI_DIR}/misc/fonts/Roboto-Medium.ttf" cmake/embed.cmake
    VERBATIM)

# --- Core: no window, no drawing ---
add_library(bsipados_core STATIC
    src/core/db_session.cpp
    src/core/dock_launcher.cpp
    src/core/games.cpp
    src/core/gesture_recognizer.cpp
    src/core/plugin_loader.cpp
    src/core/sketch.cpp
    src/core/spreadsheet.cpp
    src/core/stage_manager.cpp
    src/core/storage.cpp
    src/core/stylus_engine.cpp
    src/core/terminal_session.cpp
)
target_include_directories(bsipados_core PUBLIC include)
target_include_directories(bsipados_core SYSTEM PRIVATE deps/BriansDB)
target_link_libraries(bsipados_core PUBLIC ${CMAKE_DL_LIBS})

add_library(bsipados_net STATIC
    deps/BriansSoftwareNet/src/bs_net.c
    src/net/html_text.cpp
    src/net/net_service.cpp
    src/net/user_nat.cpp
)
target_include_directories(bsipados_net PUBLIC include PRIVATE deps/BriansSoftwareNet/include)
target_link_libraries(bsipados_net PUBLIC Threads::Threads)

# --- Shell and apps ---
add_library(bsipados_shell STATIC
    "${CMAKE_BINARY_DIR}/generated/roboto_medium.inc"
    src/shell/demo.cpp
    src/shell/shell.cpp
    src/shell/ui.cpp
    src/apps/cad_app.cpp
    src/apps/db_app.cpp
    src/apps/doc_slot.cpp
    src/apps/factory.cpp
    src/apps/files_app.cpp
    src/apps/games_app.cpp
    src/apps/notes_app.cpp
    src/apps/office_app.cpp
    src/apps/plugin_app.cpp
    src/apps/settings_app.cpp
    src/apps/terminal_app.cpp
    src/apps/web_app.cpp
)
target_include_directories(bsipados_shell PUBLIC src/shell PRIVATE src/apps "${CMAKE_BINARY_DIR}/generated")
target_compile_definitions(bsipados_shell PRIVATE BSIPADOS_VERSION="${PROJECT_VERSION}")
target_link_libraries(bsipados_shell PUBLIC bsipados_core bsipados_net imgui)

add_executable(briansiPadOS-sim src/main.cpp)
target_link_libraries(briansiPadOS-sim PRIVATE bsipados_shell SDL2::SDL2)

foreach(target bsipados_core bsipados_net bsipados_shell briansiPadOS-sim)
    target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)
endforeach()

# --- Plugins ---
add_library(calculator_bsapp MODULE plugins/calculator/calculator_plugin.cpp)
target_include_directories(calculator_bsapp PRIVATE include)
set_target_properties(calculator_bsapp PROPERTIES
    PREFIX ""
    OUTPUT_NAME "Calculator"
    SUFFIX ".bsapp"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
)
add_dependencies(briansiPadOS-sim calculator_bsapp)

# --- Tests ---
if(BSIPADOS_BUILD_TESTS)
    enable_testing()
    add_executable(core_test tests/core_test.cpp)
    target_include_directories(core_test PRIVATE plugins/calculator)
    target_link_libraries(core_test PRIVATE bsipados_core bsipados_net)
    add_executable(net_test tests/net_test.cpp)
    target_link_libraries(net_test PRIVATE bsipados_net)
    add_executable(ui_test tests/ui_test.cpp)
    target_link_libraries(ui_test PRIVATE bsipados_shell)
    # A stand-in for an iOS plugin, built the way BriansSoftwareiOS builds its own.
    add_library(ios_style_plugin MODULE tests/ios_style_plugin.cpp)
    target_link_libraries(ios_style_plugin PRIVATE imgui)
    set_target_properties(ios_style_plugin PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/test-plugins/IosStyle.bsapp")
    add_dependencies(ui_test calculator_bsapp ios_style_plugin)
    add_test(NAME core COMMAND core_test)
    add_test(NAME net COMMAND net_test)
    add_test(NAME ui COMMAND ui_test "${CMAKE_BINARY_DIR}/plugins" "${CMAKE_BINARY_DIR}/test-plugins")
    add_test(NAME headless COMMAND briansiPadOS-sim --headless --demo)
    set_tests_properties(core net ui headless PROPERTIES TIMEOUT 180)
endif()
