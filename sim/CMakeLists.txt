# Lyricue PC simulator
#
#   cmake -S sim -B sim/build && cmake --build sim/build -j
#   sim/build/lyricue_sim --demo
#
# Needs: CMake 3.16+, a C/C++17 compiler, libcurl, SDL2 (optional: headless
# mode works without it). LVGL 9.2.2 and ArduinoJson 7 are downloaded.
cmake_minimum_required(VERSION 3.16)
project(lyricue_sim C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(FW ${CMAKE_CURRENT_SOURCE_DIR}/../Lyricue)

include(FetchContent)
# SOURCE_SUBDIR trick: download only, don't add their CMake projects.
FetchContent_Declare(lvgl
  GIT_REPOSITORY https://github.com/lvgl/lvgl.git
  GIT_TAG v9.2.2 GIT_SHALLOW TRUE SOURCE_SUBDIR _none)
FetchContent_Declare(arduinojson
  GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
  GIT_TAG v7.2.1 GIT_SHALLOW TRUE SOURCE_SUBDIR _none)
FetchContent_MakeAvailable(lvgl arduinojson)

# ---- LVGL (same lv_conf.h as the firmware) ----
file(GLOB_RECURSE LVGL_SRC ${lvgl_SOURCE_DIR}/src/*.c)
add_library(lvgl STATIC ${LVGL_SRC})
target_include_directories(lvgl PUBLIC ${lvgl_SOURCE_DIR} ${FW})
target_compile_definitions(lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE)
if(NOT MSVC)
  target_compile_options(lvgl PRIVATE -w)
endif()

# ---- deps ----
find_package(CURL REQUIRED)
find_package(Threads REQUIRED)
find_package(SDL2 CONFIG QUIET)

# The .ino is plain C++; copy it so every compiler treats it as such.
configure_file(${FW}/Lyricue.ino ${CMAKE_CURRENT_BINARY_DIR}/lyricue_main.cpp COPYONLY)

add_executable(lyricue_sim
  sim_main.cpp
  sim_display.cpp
  demo.cpp
  shim/shim_core.cpp
  shim/shim_http.cpp
  shim/shim_webserver.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/lyricue_main.cpp
  ${FW}/ui.cpp
  ${FW}/spotify.cpp
  ${FW}/lyrics.cpp
  ${FW}/portal.cpp
  ${FW}/util.cpp
  ${FW}/settings.cpp)

target_include_directories(lyricue_sim PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/shim ${CMAKE_CURRENT_SOURCE_DIR} ${FW} ${arduinojson_SOURCE_DIR}/src)
target_compile_definitions(lyricue_sim PRIVATE
  ARDUINO=10819
  ARDUINOJSON_ENABLE_PROGMEM=0
  LYRICUE_SIM=1
  SIM_DEFAULT_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
target_link_libraries(lyricue_sim PRIVATE lvgl CURL::libcurl Threads::Threads)

if(SDL2_FOUND)
  target_compile_definitions(lyricue_sim PRIVATE SIM_HAVE_SDL=1)
  if(TARGET SDL2::SDL2)
    target_link_libraries(lyricue_sim PRIVATE SDL2::SDL2)
  else()
    target_link_libraries(lyricue_sim PRIVATE ${SDL2_LIBRARIES})
    target_include_directories(lyricue_sim PRIVATE ${SDL2_INCLUDE_DIRS})
  endif()
  message(STATUS "Lyricue sim: SDL2 found - window mode enabled")
else()
  message(WARNING "Lyricue sim: SDL2 not found - building headless only")
endif()

if(WIN32)
  target_link_libraries(lyricue_sim PRIVATE ws2_32)
endif()
