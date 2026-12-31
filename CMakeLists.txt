# Open Sky: Armored Core: Nexus, Nine Breaker and Last Raven in one executable,
# on ps2-port-engine. scripts/build_open_sky.py drives this.

cmake_minimum_required(VERSION 3.20)
project(open_sky LANGUAGES C CXX)

set(OPEN_SKY_GAMES "acnx;acnb;aclr" CACHE STRING "The games to link in")
set(OPEN_SKY_GENERATED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/generated" CACHE PATH "What build_open_sky.py generates")

file(READ ${CMAKE_CURRENT_LIST_DIR}/games/acnx/game.json game_json)
string(JSON OPEN_SKY_VERSION GET ${game_json} version)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/games/acnx/game.json)

# clang fuses multiply-adds on its own, and the games' floats have to round after each step.
# The prefix map keeps this PC's folder names out of the executable.
add_compile_options("-ffile-prefix-map=${CMAKE_CURRENT_LIST_DIR}/=" -ffp-contract=off)

add_subdirectory(engine/host ${CMAKE_BINARY_DIR}/ps2host)

# The launcher's fonts and logos go into the executable, so there's nothing to ship next to it.
set(assets "#pragma once\n")
foreach(asset
        kFontOrbitron700=port/fonts/orbitron-700.ttf
        kFontOrbitron900=port/fonts/orbitron-900.ttf
        kFontRajdhani600=port/fonts/rajdhani-600.ttf
        kFontRajdhani700=port/fonts/rajdhani-700.ttf
        kLogoPng=docs/brand/logo/open-sky-logo-dark.png
        kIconPng=docs/brand/icon/open-sky-icon-256.png)
    string(REGEX MATCH "^(.*)=(.*)$" _ ${asset})
    set(name ${CMAKE_MATCH_1})
    set(file ${CMAKE_CURRENT_LIST_DIR}/${CMAKE_MATCH_2})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${file})
    file(READ ${file} bytes HEX)
    string(REGEX REPLACE "(..)" "0x\\1," bytes "${bytes}")
    string(APPEND assets "inline constexpr unsigned char ${name}[] = {${bytes}};\n")
endforeach()
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/launcher_assets.h CONTENT "${assets}" @ONLY)
# only these two, as a new include folder for the whole target would recompile every game
set_source_files_properties(port/launcher.cpp port/affogato_ui.cpp PROPERTIES INCLUDE_DIRECTORIES ${CMAKE_CURRENT_BINARY_DIR})

set(sources port/open_sky_main.cpp port/common.cpp port/launcher.cpp port/settings_panel.cpp
    port/affogato_ui.cpp port/widescreen.cpp
    port/controls.cpp port/prompts.cpp)
set(definitions "")
foreach(game ${OPEN_SKY_GAMES})
    file(GLOB generated CONFIGURE_DEPENDS "${OPEN_SKY_GENERATED_DIR}/${game}/*.cpp")
    if(NOT generated)
        message(FATAL_ERROR "Nothing generated for ${game}, run: python3 scripts/build_open_sky.py pipeline")
    endif()
    list(APPEND sources port/${game}.cpp ${generated})
    string(TOUPPER ${game} upper)
    list(APPEND definitions OPEN_SKY_HAS_${upper}=1)
endforeach()
file(GLOB vu CONFIGURE_DEPENDS "${OPEN_SKY_GENERATED_DIR}/vu/*.cpp")

add_executable(open-sky ${sources} ${vu})
if(TARGET ps2_cpu_check)
    target_link_libraries(open-sky PRIVATE ps2_cpu_check)
endif()
target_link_libraries(open-sky PRIVATE ps2host)
target_compile_definitions(open-sky PRIVATE OPEN_SKY_VERSION="${OPEN_SKY_VERSION}" ${definitions})
