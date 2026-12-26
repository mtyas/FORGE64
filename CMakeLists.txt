cmake_minimum_required(VERSION 3.22)
project(FORGE64 VERSION 0.96.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(FORGE64_BUILD_CLAP "Also build the CLAP target (clap-juce-extensions)" ON)
option(FORGE64_SCRIPTING  "Embed the Lua script engine" ON)
option(FORGE64_COPY_VST3_AFTER_BUILD "Copy the Windows VST3 to the user plugin directory" ON)

include(FetchContent)

# Avoid extra system deps (webkit/curl/jack) - not needed by FORGE64.
set(JUCE_WEB_BROWSER OFF)
set(JUCE_USE_CURL OFF)
set(JUCE_JACK OFF)

# ---------------------------------------------------------------- JUCE
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG        8.0.8
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------- Lua
if(FORGE64_SCRIPTING)
  FetchContent_Declare(lua
    GIT_REPOSITORY https://github.com/lua/lua.git
    GIT_TAG        v5.4
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  cmake-not-used)
  FetchContent_MakeAvailable(lua)

  file(GLOB F64_LUA_SOURCES ${lua_SOURCE_DIR}/*.c)
  list(FILTER F64_LUA_SOURCES EXCLUDE REGEX ".*/(lua|luac|onelua)\\.c$")
  add_library(lua54 STATIC ${F64_LUA_SOURCES})
  set_target_properties(lua54 PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_include_directories(lua54 PUBLIC ${lua_SOURCE_DIR})
  if(UNIX AND NOT APPLE)
    target_compile_definitions(lua54 PUBLIC LUA_USE_LINUX)
    target_link_libraries(lua54 PUBLIC ${CMAKE_DL_LIBS} m)
  endif()
endif()

# ---------------------------------------------------------------- Plugin
juce_add_plugin(Forge64
  COMPANY_NAME               "mtyas"
  VERSION                    "0.96.0"
  IS_SYNTH                   TRUE
  NEEDS_MIDI_INPUT           TRUE
  PRODUCES_MIDI_OUTPUT       FALSE
  IS_MIDI_EFFECT             FALSE
  EDITOR_WANT_KEYBOARD_FOCUS TRUE
  COPY_PLUGIN_AFTER_BUILD    FALSE
  PLUGIN_MANUFACTURER_CODE   Frg6
  PLUGIN_CODE                Fg64
  FORMATS                    VST3 Standalone
  VST3_CATEGORIES            Instrument Drum Sampler Synthesizer
  PRODUCT_NAME               "FORGE64")

juce_generate_juce_header(Forge64)

# The factory banks and sequences are inside the plugin, so that they are there wherever it is installed
file(GLOB F64_PRESET_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/banks presets/*.bnk" "${CMAKE_CURRENT_SOURCE_DIR}/sequencer presets/*.f64seq")
juce_add_binary_data(ForgePresets NAMESPACE ForgePresets HEADER_NAME ForgePresets.h SOURCES ${F64_PRESET_FILES})
set_target_properties(ForgePresets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(Forge64 PRIVATE
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp
  Source/Engine/PadGrid.cpp
  Source/Engine/PadPreview.cpp
  Source/Engine/VoicePool.cpp
  Source/Engine/PadChain.cpp
  Source/Engine/AuxBusManager.cpp
  Source/Engine/StepSequencer.cpp
  Source/Modulation/ModSources.cpp
  Source/Modulation/ModMatrix.cpp
  Source/Scripting/LuaEngine.cpp
  Source/Scripting/ScriptPresetManager.cpp
  Source/Presets/PresetManager.cpp
  Source/UI/ModRingKnob.cpp
  Source/UI/PadGridView.cpp
  Source/UI/PadEditor.cpp
  Source/UI/ModPanel.cpp
  Source/UI/MixerFXPage.cpp
  Source/UI/SequencerPage.cpp
  Source/UI/WaveformDisplay.cpp
  Source/UI/EQGraphView.cpp
  Source/UI/CompGraphView.cpp
  Source/UI/VCFGraphView.cpp
  Source/Presets/ModulePresetManager.cpp
  Source/Presets/SequencePresetManager.cpp
  Source/UI/LuaScriptEditorWindow.cpp
  Source/UI/SequencerDrawer.cpp
  Source/UI/PresetBar.cpp
  Source/UI/PerformancePage.cpp)

target_compile_definitions(Forge64 PRIVATE
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_IGNORE_VST3_MISMATCHED_PARAMETER_ID_WARNING=1)

target_link_libraries(Forge64 PRIVATE
  ForgePresets
  juce::juce_audio_utils
  juce::juce_data_structures
  juce::juce_dsp
  juce::juce_recommended_config_flags)

if(WIN32 AND FORGE64_COPY_VST3_AFTER_BUILD)
  add_custom_command(TARGET Forge64_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${CMAKE_CURRENT_BINARY_DIR}/Forge64_artefacts/$<CONFIG>/VST3/FORGE64.vst3"
      "$ENV{LOCALAPPDATA}/Programs/Common/VST3/FORGE64.vst3"
    COMMENT "Copying FORGE64.vst3 to user VST3 directory"
  )
endif()

if(FORGE64_SCRIPTING)
  target_compile_definitions(Forge64 PRIVATE FORGE64_SCRIPTING=1)
  target_link_libraries(Forge64 PRIVATE lua54)
endif()

# ---------------------------------------------------------------- CLAP
if(FORGE64_BUILD_CLAP)
  FetchContent_Declare(clap-juce-extensions
    GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
    GIT_TAG        main)
  set(CLAP_JUCE_EXTENSIONS_BUILD_EXAMPLES OFF CACHE INTERNAL "")
  FetchContent_MakeAvailable(clap-juce-extensions)
  # Functions defined in the subdirectory are not visible in this scope;
  # the helpers file is pure function definitions, so include it here too.
  include(${clap-juce-extensions_SOURCE_DIR}/cmake/ClapTargetHelpers.cmake)

  clap_juce_extensions_plugin(TARGET Forge64
    CLAP_ID          "com.mtyas.forge64"
    CLAP_FEATURES    instrument "drum machine" synthesizer
    CLAP_DESCRIPTION "FORGE64 - A creation of mtyas"
    CLAP_MANUAL_URL  "https://forge64.audio/manual"
    CLAP_SUPPORT_URL "https://forge64.audio/support")
endif()

# ---------------------------------------------------------------- Test Audio
juce_add_console_app(test_audio
  PRODUCT_NAME "test_audio")
juce_generate_juce_header(test_audio)
target_sources(test_audio PRIVATE Source/Tests/test_audio.cpp)
target_link_libraries(test_audio PRIVATE
  Forge64
  juce::juce_audio_utils
  juce::juce_dsp)
if(FORGE64_SCRIPTING)
  target_compile_definitions(test_audio PRIVATE FORGE64_SCRIPTING=1)
  target_link_libraries(test_audio PRIVATE lua54)
endif()

# ---------------------------------------------------------------- Capture Screenshots
juce_add_console_app(capture_screenshots
  PRODUCT_NAME "capture_screenshots")
juce_generate_juce_header(capture_screenshots)
target_sources(capture_screenshots PRIVATE Source/Tests/capture_screenshots.cpp)
target_link_libraries(capture_screenshots PRIVATE
  Forge64
  juce::juce_audio_utils
  juce::juce_dsp)
if(FORGE64_SCRIPTING)
  target_compile_definitions(capture_screenshots PRIVATE FORGE64_SCRIPTING=1)
  target_link_libraries(capture_screenshots PRIVATE lua54)
endif()


