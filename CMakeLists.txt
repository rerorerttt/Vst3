cmake_minimum_required(VERSION 3.22)
project(RouteTone VERSION 1.1.0)

include(FetchContent)

FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.6
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Neural Amp Modeler Core: real captured amplifier response, not a waveshaper approximation.
FetchContent_Declare(Eigen
  URL https://github.com/eigenteam/eigen-git-mirror/archive/refs/tags/3.3.7.tar.gz)
FetchContent_GetProperties(Eigen)
if(NOT eigen_POPULATED)
  FetchContent_Populate(Eigen)
endif()

FetchContent_Declare(NAMCore
  URL https://codeload.github.com/sdatkinson/NeuralAmpModelerCore/tar.gz/c52bc01c510fefeb466b674a6f4441719f690177)
FetchContent_GetProperties(NAMCore)
if(NOT namcore_POPULATED)
  FetchContent_Populate(NAMCore)
endif()

# A real 5150 Block Letter high-gain amp capture. The capture is GPL-3.0
# licensed by its upstream collection; its notice is shipped with the plugin.
set(NAM_MODEL_FILE "${CMAKE_CURRENT_BINARY_DIR}/Resources/Models/HighGain5150.nam")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Resources/Models")
file(DOWNLOAD
  "https://raw.githubusercontent.com/pelennor2170/NAM_models/944ca6718581c60cc5365586d2f378d740e181f3/Helga%20B%205150%20BlockLetter%20-%20NoBoost.nam"
  "${NAM_MODEL_FILE}"
  STATUS NAM_MODEL_DOWNLOAD_STATUS
  TLS_VERIFY ON)
list(GET NAM_MODEL_DOWNLOAD_STATUS 0 NAM_MODEL_DOWNLOAD_CODE)
if(NOT NAM_MODEL_DOWNLOAD_CODE EQUAL 0)
  message(FATAL_ERROR "Could not download the 5150 NAM capture: ${NAM_MODEL_DOWNLOAD_STATUS}")
endif()
file(SIZE "${NAM_MODEL_FILE}" NAM_MODEL_SIZE)
if(NAM_MODEL_SIZE LESS 100000)
  message(FATAL_ERROR "The downloaded 5150 NAM capture is incomplete.")
endif()

file(GLOB_RECURSE NAM_CORE_SOURCES CONFIGURE_DEPENDS
  "${namcore_SOURCE_DIR}/NAM/*.cpp")

juce_add_binary_data(CabinetIRData
  NAMESPACE BinaryData
  SOURCES
    Resources/IR/cab_1x12_open.wav
    Resources/IR/cab_2x12_closed.wav
    Resources/IR/cab_4x12_straight.wav
    Resources/IR/cab_4x12_slant.wav
    Resources/Models/NOTICE.md
    Resources/Models/COPYING
    Resources/Models/NAMCore-LICENSE
    Resources/Models/Eigen-LICENSE
    "${NAM_MODEL_FILE}")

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
  Source/PluginProcessor.h
  ${NAM_CORE_SOURCES})
target_include_directories(RouteTone PRIVATE
  "${namcore_SOURCE_DIR}"
  "${namcore_SOURCE_DIR}/Dependencies/nlohmann"
  "${eigen_SOURCE_DIR}")
target_compile_features(RouteTone PRIVATE cxx_std_20)
target_compile_definitions(RouteTone PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  NAM_SAMPLE=float
  NAM_DEFAULT_MAX_BUFFER_SIZE=8192)
target_link_libraries(RouteTone PRIVATE
  CabinetIRData
  juce::juce_audio_utils
  juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags
         juce::juce_recommended_lto_flags
         juce::juce_recommended_warning_flags)
