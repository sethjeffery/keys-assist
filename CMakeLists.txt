cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
project(PadPlayer VERSION 0.3.1)
set(CMAKE_CXX_STANDARD 17)
add_subdirectory(JUCE)
juce_add_plugin(PadPlayer COMPANY_NAME "Seth Jeffery" BUNDLE_ID "com.customaudio.padplayer" PLUGIN_MANUFACTURER_CODE Cstm PLUGIN_CODE Pd12 FORMATS AU Standalone PRODUCT_NAME "Multitrack Playback" AU_EXPORT_PREFIX _12_Key_Pad_PlayerAU IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(PadPlayer)
target_sources(PadPlayer PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/PadStream.cpp)
target_compile_definitions(PadPlayer PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(PadPlayer PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

include(CTest)
if(BUILD_TESTING)
  juce_add_console_app(PadPlayerTests PRODUCT_NAME "PadPlayer Tests")
  juce_generate_juce_header(PadPlayerTests)
  target_sources(PadPlayerTests PRIVATE Tests/ProcessorTests.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/PadStream.cpp)
  target_include_directories(PadPlayerTests PRIVATE Source)
  target_compile_definitions(PadPlayerTests PRIVATE PADPLAYER_TESTING=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(PadPlayerTests PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_recommended_config_flags)
  add_test(NAME PadPlayerTests COMMAND PadPlayerTests)
endif()

# Separate MIDI processor identity; the v1 instrument remains unchanged.
juce_add_plugin(PadPlayerV2
  VERSION 2.0.0 COMPANY_NAME "Seth Jeffery" BUNDLE_ID "com.padplayer.v2.midifx"
  PLUGIN_MANUFACTURER_CODE PdPl PLUGIN_CODE PdV2
  FORMATS AU PRODUCT_NAME "Auto-Pad Generator" AU_EXPORT_PREFIX Pad_Player_v2AU
  IS_SYNTH FALSE IS_MIDI_EFFECT TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT TRUE
  AU_MAIN_TYPE kAudioUnitType_MIDIProcessor COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(PadPlayerV2)
target_sources(PadPlayerV2 PRIVATE Source/V2/PluginProcessor.cpp Source/V2/PluginEditor.cpp)
target_compile_definitions(PadPlayerV2 PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(PadPlayerV2 PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

if(BUILD_TESTING)
  add_executable(PadPlayerV2EngineTests Tests/V2/EngineTests.cpp)
  target_include_directories(PadPlayerV2EngineTests PRIVATE Source/V2)
  add_test(NAME PadPlayerV2EngineTests COMMAND PadPlayerV2EngineTests)
  if(APPLE)
    add_executable(PadPlayerV2AUProbe Tests/V2/AUSpike.cpp)
    target_link_libraries(PadPlayerV2AUProbe PRIVATE "-framework AudioToolbox" "-framework CoreMIDI" "-framework CoreFoundation")
  endif()
  add_executable(PadPlayerV2ProcessorTests Tests/V2/ProcessorTests.cpp)
  target_include_directories(PadPlayerV2ProcessorTests PRIVATE Source/V2 $<TARGET_PROPERTY:PadPlayerV2,INCLUDE_DIRECTORIES>)
  target_compile_definitions(PadPlayerV2ProcessorTests PRIVATE $<TARGET_PROPERTY:PadPlayerV2,COMPILE_DEFINITIONS>)
  target_link_libraries(PadPlayerV2ProcessorTests PRIVATE PadPlayerV2)
  add_test(NAME PadPlayerV2ProcessorTests COMMAND PadPlayerV2ProcessorTests)
endif()

# Independent transport-driven MIDI arranger.
juce_add_plugin(Arranger VERSION 1.0.0 COMPANY_NAME "Seth Jeffery"
  BUNDLE_ID "com.padplayer.arranger" PLUGIN_MANUFACTURER_CODE PdPl PLUGIN_CODE Arng
  FORMATS AU PRODUCT_NAME "Arranger" AU_EXPORT_PREFIX ArrangerAU
  IS_SYNTH FALSE IS_MIDI_EFFECT TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT TRUE
  AU_MAIN_TYPE kAudioUnitType_MIDIProcessor COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(Arranger)
target_sources(Arranger PRIVATE Source/Arranger/PluginProcessor.cpp Source/Arranger/PluginEditor.cpp)
target_compile_definitions(Arranger PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(Arranger PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
if(BUILD_TESTING)
  add_executable(ArrangerTests Tests/Arranger/ProcessorTests.cpp)
  target_include_directories(ArrangerTests PRIVATE Source/Arranger $<TARGET_PROPERTY:Arranger,INCLUDE_DIRECTORIES>)
  target_compile_definitions(ArrangerTests PRIVATE $<TARGET_PROPERTY:Arranger,COMPILE_DEFINITIONS>)
  target_link_libraries(ArrangerTests PRIVATE Arranger)
  add_test(NAME ArrangerTests COMMAND ArrangerTests)
  add_executable(ArrangerEditingTests Tests/Arranger/EditingTests.cpp)
  target_include_directories(ArrangerEditingTests PRIVATE Source/Arranger $<TARGET_PROPERTY:Arranger,INCLUDE_DIRECTORIES>)
  target_compile_definitions(ArrangerEditingTests PRIVATE $<TARGET_PROPERTY:Arranger,COMPILE_DEFINITIONS>)
  target_link_libraries(ArrangerEditingTests PRIVATE Arranger)
  add_test(NAME ArrangerEditingTests COMMAND ArrangerEditingTests)
  set_tests_properties(ArrangerEditingTests PROPERTIES TIMEOUT 30)
  option(ARRANGER_SANITIZERS "Check Arranger editing with undefined behavior sanitizer" OFF)
  if(ARRANGER_SANITIZERS)
    set_source_files_properties(Source/Arranger/PluginProcessor.cpp Source/Arranger/PluginEditor.cpp
      PROPERTIES COMPILE_OPTIONS "-fsanitize=undefined;-fno-omit-frame-pointer")
    foreach(test ArrangerTests ArrangerEditingTests)
      target_compile_options(${test} PRIVATE -fsanitize=undefined -fno-omit-frame-pointer)
      target_link_options(${test} PRIVATE -fsanitize=undefined)
    endforeach()
  endif()

endif()

if(BUILD_TESTING AND APPLE)
  add_executable(ArrangerAUProbe Tests/Arranger/AUProbe.cpp)
  target_link_libraries(ArrangerAUProbe PRIVATE "-framework AudioToolbox" "-framework CoreMIDI" "-framework CoreFoundation")
endif()
