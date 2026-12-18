cmake_minimum_required(VERSION 3.22)
project(RouteTone VERSION 1.0.0)

include(FetchContent)
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.6
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_binary_data(CabinetIRData
  NAMESPACE BinaryData
  SOURCES
    Resources/IR/cab_1x12_open.wav
    Resources/IR/cab_2x12_closed.wav
    Resources/IR/cab_4x12_straight.wav
    Resources/IR/cab_4x12_slant.wav)

juce_add_plugin(RouteTone
  COMPANY_NAME "RouteTone Audio"
  BUNDLE_ID "audio.routetone.amp"
  PLUGIN_MANUFACTURER_CODE RtTa
  PLUGIN_CODE Rt01
  FORMATS VST3
  PRODUCT_NAME "RouteTone"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)

juce_generate_juce_header(RouteTone)
target_sources(RouteTone PRIVATE
  Source/PluginProcessor.cpp
  Source/PluginProcessor.h)
target_compile_features(RouteTone PRIVATE cxx_std_17)
target_compile_definitions(RouteTone PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(RouteTone PRIVATE
  CabinetIRData
  juce::juce_audio_utils
  juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags
         juce::juce_recommended_lto_flags
         juce::juce_recommended_warning_flags)
