cmake_minimum_required(VERSION 3.20)
project(crosspoint_sim C CXX)

# The host simulator: the real firmware sources (src/, lib/, freeink-sdk/) built for macOS/Linux
# with only the hardware edges replaced (sim/shim, sim/hal, sim/input). See sim/README.md.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# GNU mode on Linux predefines `unix` and `linux`; device code uses them as names.
add_compile_options(-Uunix -Ulinux)
set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

get_filename_component(REPO "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(SIM "${CMAKE_CURRENT_SOURCE_DIR}")
set(SDK "${REPO}/freeink-sdk")
set(GEN "${CMAKE_BINARY_DIR}/gen")
find_package(Python3 REQUIRED COMPONENTS Interpreter)

if(NOT EXISTS "${SDK}/libs/hardware/InputManager/src/InputManager.cpp")
  message(FATAL_ERROR "freeink-sdk is empty: run `git submodule update --init freeink-sdk`")
endif()

# ---- The device build's SDK patches (scripts/patch_freeink_sdk.py), applied the same way: once ---
file(GLOB SDK_PATCHES "${REPO}/patches/freeink-sdk/*.patch")
list(SORT SDK_PATCHES)
foreach(patch IN LISTS SDK_PATCHES)
  execute_process(COMMAND git -C "${SDK}" apply --reverse --check "${patch}" RESULT_VARIABLE applied
                  OUTPUT_QUIET ERROR_QUIET)
  if(NOT applied EQUAL 0)
    execute_process(COMMAND git -C "${SDK}" apply "${patch}" RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "freeink-sdk patch ${patch} applies neither way: refresh it against the submodule")
    endif()
    message(STATUS "Patched freeink-sdk: ${patch}")
  endif()
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SDK_PATCHES})

# ---- The device's own build flags (platformio.agentlink.ini), so limits and gates match ---------
set(SIM_PIO_ENV "agentlink-x4pro" CACHE STRING "PlatformIO env whose build_flags the sim uses")
execute_process(
  COMMAND "${Python3_EXECUTABLE}" "${SIM}/tools/pio_flags.py" "${SIM_PIO_ENV}"
  OUTPUT_VARIABLE PIO_FLAGS_RAW
  RESULT_VARIABLE PIO_FLAGS_RC)
if(NOT PIO_FLAGS_RC EQUAL 0)
  message(FATAL_ERROR "sim/tools/pio_flags.py failed")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${REPO}/platformio.ini" "${REPO}/platformio.agentlink.ini")
string(REPLACE "\n" ";" PIO_FLAGS "${PIO_FLAGS_RAW}")
set(SIM_DEFINES "")
foreach(flag IN LISTS PIO_FLAGS)
  if(flag MATCHES "^-D(.+)$")
    list(APPEND SIM_DEFINES "${CMAKE_MATCH_1}")
  endif()
endforeach()
list(APPEND SIM_DEFINES SIM_HOST=1 ARDUINOJSON_ENABLE_PROGMEM=0)

# The desktop window (crosspoint-sim --window). Off by default: the headless build needs no SDL.
option(SIM_SDL "Build the SDL2 window (sim/window)" OFF)
if(SIM_SDL)
  list(APPEND CMAKE_PREFIX_PATH /opt/homebrew /usr/local)
  find_package(SDL2 REQUIRED)
endif()

# ---- Third-party headers the firmware pulls from PlatformIO lib_deps ---------------------------
include(FetchContent)
set(FETCHCONTENT_QUIET ON)
FetchContent_Declare(ArduinoJson
  GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
  GIT_TAG v7.4.2
  GIT_SHALLOW TRUE)
FetchContent_GetProperties(ArduinoJson)
if(NOT arduinojson_POPULATED)
  FetchContent_Populate(ArduinoJson)
endif()

# ---- Generated sources ---------------------------------------------------------------------------
# I18n: the same ignored files in lib/I18n that platformio's pre-script writes. lib/I18n/I18n.h
# includes "I18nKeys.h" from its own directory, so a second copy elsewhere would mix two key
# tables after a device build (which writes its own, stripped set). Made here only when missing
# or older than the translations; a device build's newer set is used as it is.
file(GLOB I18N_YAML "${REPO}/lib/I18n/translations/*.yaml")
set(I18N_OUT "${REPO}/lib/I18n/I18nKeys.h" "${REPO}/lib/I18n/I18nStrings.h" "${REPO}/lib/I18n/I18nStrings.cpp")
add_custom_command(
  OUTPUT ${I18N_OUT}
  COMMAND "${Python3_EXECUTABLE}" "${REPO}/scripts/gen_i18n.py" "${REPO}/lib/I18n/translations" "${REPO}/lib/I18n"
  DEPENDS ${I18N_YAML} "${REPO}/scripts/gen_i18n.py"
  COMMENT "gen_i18n.py -> lib/I18n")
add_custom_target(sim_gen DEPENDS ${I18N_OUT})

# ---- Include paths: sim shims first, so they win over any device header of the same name --------
set(SIM_INCLUDES
  "${SIM}/shim" "${SIM}/input/shim" "${SIM}/hal/shim" "${SIM}/host" "${SIM}"
  "${arduinojson_SOURCE_DIR}/src"
  "${REPO}/src")
file(GLOB LIB_DIRS LIST_DIRECTORIES true "${REPO}/lib/*")
foreach(d IN LISTS LIB_DIRS)
  if(IS_DIRECTORY "${d}")
    list(APPEND SIM_INCLUDES "${d}")
    foreach(sub include src)
      if(IS_DIRECTORY "${d}/${sub}")
        list(APPEND SIM_INCLUDES "${d}/${sub}")
      endif()
    endforeach()
  endif()
endforeach()
file(GLOB SDK_LIB_DIRS LIST_DIRECTORIES true "${SDK}/libs/*/*")
foreach(d IN LISTS SDK_LIB_DIRS)
  if(IS_DIRECTORY "${d}/include")
    list(APPEND SIM_INCLUDES "${d}/include")
  endif()
  if(IS_DIRECTORY "${d}/src")
    list(APPEND SIM_INCLUDES "${d}/src")
  endif()
endforeach()

function(sim_target t)
  target_include_directories(${t} PRIVATE ${SIM_INCLUDES})
  target_compile_definitions(${t} PRIVATE ${SIM_DEFINES})
  # Device code is warning-clean for its own toolchain, not the host's.
  target_compile_options(${t} PRIVATE $<IF:$<CXX_COMPILER_ID:Clang,AppleClang>,-Wno-everything,-w>)
  add_dependencies(${t} sim_gen)
endfunction()

# ---- Components ---------------------------------------------------------------------------------
# Each sim/<dir> is globbed so its owner can add files without touching this file.
file(GLOB SIM_HOST_SRC CONFIGURE_DEPENDS "${SIM}/host/*.cpp" "${SIM}/shim/*.cpp")
file(GLOB SIM_INPUT_SRC CONFIGURE_DEPENDS "${SIM}/input/*.cpp")
file(GLOB SIM_HAL_SRC CONFIGURE_DEPENDS "${SIM}/hal/*.cpp")
file(GLOB SIM_APP_SRC CONFIGURE_DEPENDS "${SIM}/app/*.cpp")
file(GLOB SIM_RUNNER_SRC CONFIGURE_DEPENDS "${SIM}/runner/*.cpp")
file(GLOB SIM_DAEMON_SRC CONFIGURE_DEPENDS "${SIM}/daemon/*.cpp")

add_library(sim_host STATIC ${SIM_HOST_SRC})
sim_target(sim_host)

# The real gesture code (all of touch and buttons) over the fake I2C and pins in sim/input.
add_library(sim_input STATIC ${SIM_INPUT_SRC} "${SDK}/libs/hardware/InputManager/src/InputManager.cpp")
sim_target(sim_input)
target_link_libraries(sim_input PUBLIC sim_host)

# The device's link layer, with the device's model limits (UsbPort.cpp is the Arduino CDC port; the
# sim has its own ports).
file(GLOB AGENTLINK_SRC "${REPO}/lib/AgentLink/src/*.cpp")
list(FILTER AGENTLINK_SRC EXCLUDE REGEX "/UsbPort\\.cpp$")
add_library(sim_agentlink STATIC ${AGENTLINK_SRC}
  "${REPO}/lib/Detools/src/detools_impl.c" "${REPO}/lib/Detools/src/heatshrink_impl.c")
sim_target(sim_agentlink)
target_link_libraries(sim_agentlink PUBLIC sim_host)

if(SIM_DAEMON_SRC)
  add_library(sim_daemon STATIC ${SIM_DAEMON_SRC})
  sim_target(sim_daemon)
  target_link_libraries(sim_daemon PUBLIC sim_agentlink sim_host)
endif()

# The scenario runner without its main() (sim/runner/main.cpp joins the firmware in firmware.cmake).
list(FILTER SIM_RUNNER_SRC EXCLUDE REGEX "/main\\.cpp$")
if(SIM_RUNNER_SRC)
  add_library(sim_runner STATIC ${SIM_RUNNER_SRC})
  sim_target(sim_runner)
  target_link_libraries(sim_runner PUBLIC sim_agentlink sim_host)
endif()

# The WebSocket client port to a running daemon (no dependencies; also built without SDL).
file(GLOB SIM_LINK_SRC CONFIGURE_DEPENDS "${SIM}/link/*.cpp")
if(SIM_LINK_SRC)
  add_library(sim_link STATIC ${SIM_LINK_SRC})
  sim_target(sim_link)
  target_link_libraries(sim_link PUBLIC sim_agentlink sim_host)
endif()

# The firmware: real sources, listed in firmware.cmake.
include("${SIM}/firmware.cmake" OPTIONAL RESULT_VARIABLE HAVE_FIRMWARE)

# The window (SDL2) and the ws link join the runner only; the firmware and the other targets never see SDL.
if(SIM_SDL)
  file(GLOB SIM_WINDOW_SRC CONFIGURE_DEPENDS "${SIM}/window/*.cpp")
  add_library(sim_window STATIC ${SIM_WINDOW_SRC})
  sim_target(sim_window)
  target_link_libraries(sim_window PUBLIC sim_host SDL2::SDL2)
endif()
if(TARGET crosspoint-sim)
  if(TARGET sim_link)
    target_link_libraries(crosspoint-sim PRIVATE sim_link)
  endif()
  if(SIM_SDL)
    target_link_libraries(crosspoint-sim PRIVATE sim_window)
    target_compile_definitions(crosspoint-sim PRIVATE SIM_SDL=1)
  endif()
endif()

# Component tests, one executable per sim/<dir>/test/*.cpp.
enable_testing()
file(GLOB SIM_COMPONENT_TESTS CONFIGURE_DEPENDS "${SIM}/*/test/*_test.cpp")
foreach(src IN LISTS SIM_COMPONENT_TESTS)
  get_filename_component(name "${src}" NAME_WE)
  get_filename_component(dir "${src}" DIRECTORY)
  get_filename_component(comp "${dir}/.." ABSOLUTE)
  get_filename_component(comp "${comp}" NAME)
  add_executable(${name} "${src}")
  sim_target(${name})
  if(TARGET sim_${comp})
    target_link_libraries(${name} PRIVATE sim_${comp})
  endif()
  target_link_libraries(${name} PRIVATE sim_host)
  add_test(NAME ${name} COMMAND ${name})
endforeach()
