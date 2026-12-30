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

set(sources port/open_sky_main.cpp port/common.cpp)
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
