cmake_minimum_required(VERSION 3.22)
project(PsyPhase VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(DEFINED PSY_JUCE_DIR)
  add_subdirectory(${PSY_JUCE_DIR} juce EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(PsyPhase
  COMPANY_NAME "Erreti"
  BUNDLE_ID "it.erreti.psyphase"
  PLUGIN_MANUFACTURER_CODE Errt
  PLUGIN_CODE Pphs
  FORMATS VST3
  VST3_CATEGORIES Fx Tools
  PRODUCT_NAME "PsyPhase"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(PsyPhase PRIVATE PluginProcessor.cpp PluginEditor.cpp Analysis.cpp)
juce_add_binary_data(PsyPhaseData SOURCES ChakraPetch-Medium.ttf ChakraPetch-SemiBold.ttf)
target_compile_definitions(PsyPhase PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(PsyPhase PRIVATE PsyPhaseData juce::juce_audio_processors juce::juce_gui_basics
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
