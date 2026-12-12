cmake_minimum_required(VERSION 3.22)
project(NoxenzRiser VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(NoxenzRiser
  COMPANY_NAME "Noxenz" PLUGIN_MANUFACTURER_CODE Noxz PLUGIN_CODE Nxrs
  FORMATS VST3 PRODUCT_NAME "Noxenz Riser"
  IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE)
target_sources(NoxenzRiser PRIVATE Plugin.cpp)
target_compile_definitions(NoxenzRiser PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(NoxenzRiser PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
