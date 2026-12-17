# Host tests for lib/AgentLink. Standalone or through the firmware host suite (test/CMakeLists.txt):
# cmake -S lib/AgentLink/test -B build/al && cmake --build build/al && ctest --test-dir build/al
# Offline builds can set -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=<googletest>.
cmake_minimum_required(VERSION 3.16)
project(agentlink_tests C CXX)

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
  enable_testing()
endif()

include(FetchContent)
if(NOT TARGET GTest::gtest_main)
  FetchContent_Declare(googletest GIT_REPOSITORY https://github.com/google/googletest.git GIT_TAG v1.17.0)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
endif()
include(GoogleTest)

get_filename_component(AGENTLINK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(AGENTLINK_SOURCES ${AGENTLINK_ROOT}/src/Frame.cpp ${AGENTLINK_ROOT}/src/Cbor.cpp ${AGENTLINK_ROOT}/src/Model.cpp
                      ${AGENTLINK_ROOT}/src/Link.cpp ${AGENTLINK_ROOT}/src/BleFrag.cpp
                      ${AGENTLINK_ROOT}/src/Sha256.cpp ${AGENTLINK_ROOT}/src/Ota.cpp ${AGENTLINK_ROOT}/src/Needle.cpp
                      ${AGENTLINK_ROOT}/src/Stroke.cpp)

# The delta decoder (lib/Detools): vendored C, built as the firmware builds it.
get_filename_component(DETOOLS_ROOT "${AGENTLINK_ROOT}/../Detools" ABSOLUTE)
add_library(agentlink_detools STATIC ${DETOOLS_ROOT}/src/detools_impl.c ${DETOOLS_ROOT}/src/heatshrink_impl.c)
target_include_directories(agentlink_detools PUBLIC ${DETOOLS_ROOT}/src)

add_library(agentlink_core STATIC ${AGENTLINK_SOURCES})
target_include_directories(agentlink_core PUBLIC ${AGENTLINK_ROOT}/include)
target_compile_options(agentlink_core PRIVATE -Wall -Wextra -Werror)
target_link_libraries(agentlink_core PUBLIC agentlink_detools)
# The X4 Pro's model limits (platformio.agentlink.ini, env agentlink-x4pro): 15 sessions, 4 requests, its caps.tc.
target_compile_definitions(agentlink_core PUBLIC AGENTLINK_MAX_SESSIONS=15 AGENTLINK_MAX_ATTENTIONS=4
                           AGENTLINK_MAX_QUESTIONS=6 AGENTLINK_MAX_QUESTION_OPTS=6 AGENTLINK_QUESTION_DESC_CAP=121
                           AGENTLINK_TC_CHARSET=1 AGENTLINK_TC_TITLE=120 AGENTLINK_TC_TEXT=640 AGENTLINK_TC_OPT=48
                           AGENTLINK_MAX_PAYLOAD=8192)

add_executable(AgentLinkTest AgentLinkTest.cpp BleFragTest.cpp OtaTest.cpp StrokeTest.cpp LinkPowerTest.cpp)
target_include_directories(AgentLinkTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(AgentLinkTest PRIVATE agentlink_core GTest::gtest_main)
target_compile_options(AgentLinkTest PRIVATE -Wall -Wextra)
# The delta fixture (from the StopWatch's protocol/fixtures/ota): base.bin -> new.bin by detools.
target_compile_definitions(AgentLinkTest PRIVATE AGENTLINK_OTA_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/ota")
gtest_discover_tests(AgentLinkTest)

# The device side of the end-to-end test (tools/usb_e2e.py): the library on a pseudo-terminal.
if(UNIX)
  add_executable(agentlink_pty_device ${AGENTLINK_ROOT}/tools/pty_device.cpp)
  target_link_libraries(agentlink_pty_device PRIVATE agentlink_core)
endif()
