# Host tests and previews for lib/AgentUi. Standalone or through the firmware host suite (test/CMakeLists.txt):
# cmake -S lib/AgentUi/test -B build/aui -G Ninja && cmake --build build/aui && ctest --test-dir build/aui
# Previews: build/aui/agentui_preview build/aui/preview && python3 lib/AgentUi/tools/preview.py
# Offline builds can set -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=<googletest>.
cmake_minimum_required(VERSION 3.16)
project(agentui_tests C CXX)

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

get_filename_component(AGENTUI_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
get_filename_component(AGENTLINK_ROOT "${AGENTUI_ROOT}/../AgentLink" ABSOLUTE)

# The Deck and Gauges read lib/AgentLink's model, so its Model.cpp comes along, with the X4 Pro's
# limits (12 sessions, 4 requests) as the agentlink-x4pro env sets them.
add_library(agentui STATIC ${AGENTUI_ROOT}/src/Text.cpp ${AGENTUI_ROOT}/src/Format.cpp ${AGENTUI_ROOT}/src/Kinds.cpp
                           ${AGENTUI_ROOT}/src/Kit.cpp ${AGENTUI_ROOT}/src/Legend.cpp ${AGENTUI_ROOT}/src/Deck.cpp
                           ${AGENTUI_ROOT}/src/Gauges.cpp ${AGENTUI_ROOT}/src/Review.cpp ${AGENTUI_ROOT}/src/Focus.cpp
                           ${AGENTUI_ROOT}/src/Pulse.cpp ${AGENTUI_ROOT}/src/Colophon.cpp ${AGENTUI_ROOT}/src/Home.cpp ${AGENTUI_ROOT}/src/Parts.cpp
                           ${AGENTLINK_ROOT}/src/Model.cpp)
target_include_directories(agentui PUBLIC ${AGENTUI_ROOT}/include ${AGENTUI_ROOT}/include/AgentUi
                                          ${AGENTLINK_ROOT}/include)
target_compile_definitions(agentui PUBLIC AGENTLINK_MAX_SESSIONS=12 AGENTLINK_MAX_ATTENTIONS=4)
target_compile_options(agentui PRIVATE -Wall -Wextra -Werror)

# The host canvas and the scenes, shared by the tests and the previews.
add_library(agentui_host STATIC RecordCanvas.cpp Scenes.cpp DeckScenes.cpp ReviewScenes.cpp FocusScenes.cpp PulseScenes.cpp
                                ColophonScenes.cpp HomeScenes.cpp)
target_include_directories(agentui_host PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(agentui_host PUBLIC agentui)
target_compile_options(agentui_host PRIVATE -Wall -Wextra)

add_executable(AgentUiTest BoxTest.cpp TextTest.cpp FormatTest.cpp KindsTest.cpp KitTest.cpp LegendTest.cpp DeckTest.cpp
                           GaugesTest.cpp ReviewTest.cpp FocusTest.cpp FocusNowTest.cpp PulseTest.cpp ColophonTest.cpp
                           HomeTest.cpp PartsTest.cpp CalmTest.cpp PetTest.cpp)
target_link_libraries(AgentUiTest PRIVATE agentui_host GTest::gtest_main)
target_compile_options(AgentUiTest PRIVATE -Wall -Wextra)
gtest_discover_tests(AgentUiTest)

add_executable(agentui_preview preview_main.cpp)
target_link_libraries(agentui_preview PRIVATE agentui_host)
