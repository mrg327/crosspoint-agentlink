# The firmware sources the sim compiles for real. Globs, so new activity files join automatically.
# What is NOT here is replaced in sim/hal (hardware) or sim/app (the inline render scheduler and
# screen routes, the AgentLink USB transport and radio stubs, and link-time stubs for reader code
# an empty SD card never reaches).

file(GLOB FW_SRC CONFIGURE_DEPENDS
  "${REPO}/src/activities/agentlink/*.cpp"
  "${REPO}/lib/AgentUi/src/*.cpp"
  "${REPO}/lib/GfxRenderer/*.cpp"
  "${REPO}/lib/EpdFont/*.cpp"
  "${REPO}/lib/Utf8/*.cpp"
  "${REPO}/lib/Logging/*.cpp"
  "${REPO}/lib/I18n/*.cpp"
  "${REPO}/lib/Memory/*.cpp"
  "${REPO}/lib/OtShaper/*.cpp"
  "${REPO}/lib/FsHelpers/*.cpp"
  "${REPO}/lib/MiniBidi/*.cpp"
  "${REPO}/lib/MiniBidi/*.c"
  "${REPO}/lib/uzlib/src/*.c"
  "${SDK}/libs/ui/FreeInkUI/src/*.cpp"
  "${REPO}/lib/InflateReader/*.cpp"
  "${REPO}/src/components/themes/*.cpp"
  "${REPO}/src/components/themes/*/*.cpp"
)
list(FILTER FW_SRC EXCLUDE REGEX "/lib/I18n/I18nStrings\\.cpp$")
list(APPEND FW_SRC
  "${REPO}/lib/I18n/I18nStrings.cpp"
  "${REPO}/src/activities/Activity.cpp"
  "${REPO}/src/activities/ActivityManager.cpp"
  "${REPO}/src/activities/util/FrontlightPanelActivity.cpp"
  "${REPO}/src/util/ButtonNavigator.cpp"
  "${REPO}/src/MappedInputManager.cpp"
  "${REPO}/src/CrossPointSettings.cpp"
  "${REPO}/src/agentlink/AgentDay.cpp"
  "${REPO}/src/agentlink/AgentGlow.cpp"
  "${REPO}/src/agentlink/AgentLinkCore.cpp"
  "${REPO}/src/agentlink/AgentLoop.cpp"
  "${REPO}/src/MainLoopActions.cpp"
  "${REPO}/lib/hal/HalDisplay.cpp"
  "${REPO}/lib/hal/HalGPIO.cpp"
  "${REPO}/lib/hal/HalFrontlight.cpp"
  "${REPO}/lib/Serialization/PersistableStore.cpp"
  "${REPO}/src/components/UITheme.cpp"
  "${REPO}/src/RecentBooksStore.cpp"
  "${REPO}/src/SettingsList.cpp"
  "${REPO}/src/ReaderFontSizes.cpp"
  "${REPO}/src/util/BookProgress.cpp"
  "${REPO}/src/util/PluginLocations.cpp"
  "${REPO}/src/components/UiAppHost.cpp"
  "${SDK}/libs/hardware/FrontlightManager/src/FrontlightManager.cpp"
  "${SDK}/libs/hardware/MemoryManager/src/MemoryManager.cpp"
)
set_source_files_properties("${REPO}/lib/I18n/I18nStrings.cpp" PROPERTIES GENERATED TRUE)

# The packed built-in font tables, as platformio.ini's pre-script makes them.
file(GLOB BUILTIN_FONT_HEADERS "${REPO}/lib/EpdFont/builtinFonts/*.h")
add_custom_command(
  OUTPUT "${GEN}/builtin_fonts/BuiltinFontsShared.generated.h"
  COMMAND "${Python3_EXECUTABLE}" "${REPO}/lib/EpdFont/scripts/share_builtin_tables.py"
          "${REPO}/lib/EpdFont/builtinFonts" "${GEN}/builtin_fonts"
  DEPENDS ${BUILTIN_FONT_HEADERS} "${REPO}/lib/EpdFont/scripts/share_builtin_tables.py")
add_custom_target(sim_fonts DEPENDS "${GEN}/builtin_fonts/BuiltinFontsShared.generated.h")

# The SDK's font engine (FreeType inside), as the device links it for TTF fonts.
set(FONT_ROOT "${SDK}/libs/font/FreeInkFont")
file(GLOB FONT_SRC CONFIGURE_DEPENDS "${FONT_ROOT}/src/*.c" "${FONT_ROOT}/src/*.cpp" "${FONT_ROOT}/src/freetype/*.c")
add_library(sim_font STATIC ${FONT_SRC})
sim_target(sim_font)
target_include_directories(sim_font PRIVATE "${FONT_ROOT}/third_party/freetype/include" "${FONT_ROOT}/third_party/stb")

file(GLOB SIM_HAL_SRC CONFIGURE_DEPENDS "${SIM}/hal/*.cpp")
file(GLOB SIM_APP_SRC CONFIGURE_DEPENDS "${SIM}/app/*.cpp")

add_library(sim_firmware STATIC ${FW_SRC} ${SIM_HAL_SRC} ${SIM_APP_SRC})
sim_target(sim_firmware)
target_include_directories(sim_firmware BEFORE PRIVATE "${GEN}/builtin_fonts")
target_compile_definitions(sim_firmware PRIVATE CROSSPOINT_PACKED_BUILTIN_FONTS)
add_dependencies(sim_firmware sim_fonts)
target_link_libraries(sim_firmware PUBLIC sim_font sim_input sim_agentlink sim_host)

set(SIM_EXE_LIBS sim_firmware)
if(TARGET sim_runner)
  list(APPEND SIM_EXE_LIBS sim_runner)
endif()
if(TARGET sim_daemon)
  list(APPEND SIM_EXE_LIBS sim_daemon)
endif()
if(EXISTS "${SIM}/runner/main.cpp")
  add_executable(crosspoint-sim "${SIM}/runner/main.cpp")
  sim_target(crosspoint-sim)
  target_link_libraries(crosspoint-sim PRIVATE ${SIM_EXE_LIBS})
endif()

# A link probe while the runner is not there yet: boots and paints once.
if(EXISTS "${SIM}/app/probe/probe_main.cpp")
  add_executable(sim-probe "${SIM}/app/probe/probe_main.cpp")
  sim_target(sim-probe)
  target_link_libraries(sim-probe PRIVATE ${SIM_EXE_LIBS})
endif()
