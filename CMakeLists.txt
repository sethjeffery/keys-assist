cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
project(KeysAssist VERSION 0.3.1)
set(CMAKE_CXX_STANDARD 17)
add_subdirectory(JUCE)
include(CTest)

juce_add_binary_data(KeysAssistAssets SOURCES Source/Assets/overlay.png)
set(shared_editor Source/Shared/EditorComponents.cpp Source/Shared/MidiControls.cpp)

function(configure_keys_assist_plugin target)
  juce_generate_juce_header(${target})
  target_sources(${target} PRIVATE ${shared_editor} ${ARGN})
  target_compile_definitions(${target} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(${target} PRIVATE KeysAssistAssets juce::juce_audio_utils
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endfunction()

juce_add_plugin(MultitrackPlayback
  COMPANY_NAME "Keys Assist" BUNDLE_ID "com.customaudio.padplayer"
  PLUGIN_MANUFACTURER_CODE Cstm PLUGIN_CODE Pd12 FORMATS AU Standalone
  PRODUCT_NAME "Multitrack Playback" AU_EXPORT_PREFIX _12_Key_Pad_PlayerAU
  IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)
set(multitrack_sources
  Source/MultitrackPlayback/MultitrackPlaybackProcessor.cpp
  Source/MultitrackPlayback/MultitrackPlaybackEditor.cpp
  Source/MultitrackPlayback/TrackStream.cpp)
configure_keys_assist_plugin(MultitrackPlayback ${multitrack_sources})

# Keep the AU factory and component identity used by the bundled MainStage concert.
juce_add_plugin(GenerativePad
  VERSION 2.0.0 COMPANY_NAME "Keys Assist" BUNDLE_ID "com.padplayer.v2.midifx"
  PLUGIN_MANUFACTURER_CODE PdPl PLUGIN_CODE PdV2 FORMATS AU
  PRODUCT_NAME "Generative Pad" AU_EXPORT_PREFIX Pad_Player_v2AU
  IS_SYNTH FALSE IS_MIDI_EFFECT TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT TRUE
  AU_MAIN_TYPE kAudioUnitType_MIDIProcessor COPY_PLUGIN_AFTER_BUILD FALSE)
set(modulation_editor Source/Shared/ModulationPanel.cpp)
configure_keys_assist_plugin(GenerativePad ${modulation_editor}
  Source/GenerativePad/GenerativePadProcessor.cpp Source/GenerativePad/GenerativePadEditor.cpp)

juce_add_plugin(GenerativeModulation
  VERSION 1.1.0 COMPANY_NAME "Keys Assist" BUNDLE_ID "com.padplayer.generativemodulation"
  PLUGIN_MANUFACTURER_CODE PdPl PLUGIN_CODE GnMd FORMATS AU
  PRODUCT_NAME "Modulator" AU_EXPORT_PREFIX GenerativeModulationAU
  IS_SYNTH FALSE IS_MIDI_EFFECT TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT TRUE
  AU_MAIN_TYPE kAudioUnitType_MIDIProcessor COPY_PLUGIN_AFTER_BUILD FALSE)
configure_keys_assist_plugin(GenerativeModulation ${modulation_editor}
  Source/GenerativeModulation/GenerativeModulationProcessor.cpp
  Source/GenerativeModulation/GenerativeModulationEditor.cpp
  Source/GenerativeModulation/ModulatorPanel.cpp)

juce_add_plugin(Arranger
  VERSION 1.0.1 COMPANY_NAME "Keys Assist" BUNDLE_ID "com.padplayer.arranger"
  PLUGIN_MANUFACTURER_CODE PdPl PLUGIN_CODE Arng FORMATS AU
  PRODUCT_NAME "Arranger" AU_EXPORT_PREFIX ArrangerAU
  IS_SYNTH FALSE IS_MIDI_EFFECT TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT TRUE
  AU_MAIN_TYPE kAudioUnitType_MIDIProcessor COPY_PLUGIN_AFTER_BUILD FALSE)
configure_keys_assist_plugin(Arranger
  Source/Arranger/ArrangerProcessor.cpp Source/Arranger/ArrangerEditor.cpp
  Source/Arranger/SongState.cpp)
include(cmake/ArrangerAudioUnit.cmake)

if(BUILD_TESTING)
  juce_add_console_app(MultitrackPlaybackTests PRODUCT_NAME "Multitrack Playback Tests")
  juce_generate_juce_header(MultitrackPlaybackTests)
  target_sources(MultitrackPlaybackTests PRIVATE
    Tests/MultitrackPlayback/ProcessorTests.cpp ${multitrack_sources} ${shared_editor})
  target_include_directories(MultitrackPlaybackTests PRIVATE Source/MultitrackPlayback)
  target_compile_definitions(MultitrackPlaybackTests PRIVATE MULTITRACK_PLAYBACK_TESTING=1
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(MultitrackPlaybackTests PRIVATE KeysAssistAssets juce::juce_audio_utils
    juce::juce_recommended_config_flags)
  add_test(NAME MultitrackPlaybackTests COMMAND MultitrackPlaybackTests)

  add_executable(GenerativePadEngineTests Tests/GenerativePad/EngineTests.cpp)
  target_include_directories(GenerativePadEngineTests PRIVATE Source/GenerativePad)
  add_test(NAME GenerativePadEngineTests COMMAND GenerativePadEngineTests)

  function(add_plugin_test test plugin source)
    add_executable(${test} ${source})
    target_include_directories(${test} PRIVATE Source/${plugin} $<TARGET_PROPERTY:${plugin},INCLUDE_DIRECTORIES>)
    target_compile_definitions(${test} PRIVATE $<TARGET_PROPERTY:${plugin},COMPILE_DEFINITIONS>)
    target_link_libraries(${test} PRIVATE ${plugin})
    add_test(NAME ${test} COMMAND ${test})
  endfunction()
  add_plugin_test(GenerativePadProcessorTests GenerativePad Tests/GenerativePad/ProcessorTests.cpp)
  add_plugin_test(GenerativeModulationTests GenerativeModulation Tests/GenerativeModulation/ProcessorTests.cpp)
  add_plugin_test(ArrangerTests Arranger Tests/Arranger/ProcessorTests.cpp)
  add_plugin_test(ArrangerEditingTests Arranger Tests/Arranger/EditingTests.cpp)
  set_tests_properties(ArrangerEditingTests PROPERTIES TIMEOUT 30)

  option(ARRANGER_SANITIZERS "Check Arranger editing with undefined behavior sanitizer" OFF)
  if(ARRANGER_SANITIZERS)
    set_source_files_properties(Source/Arranger/ArrangerProcessor.cpp Source/Arranger/ArrangerEditor.cpp
      PROPERTIES COMPILE_OPTIONS "-fsanitize=undefined;-fno-omit-frame-pointer")
    foreach(test ArrangerTests ArrangerEditingTests)
      target_compile_options(${test} PRIVATE -fsanitize=undefined -fno-omit-frame-pointer)
      target_link_options(${test} PRIVATE -fsanitize=undefined)
    endforeach()
  endif()
  if(APPLE)
    add_executable(GenerativeModulationAUProbe Tests/GenerativePad/AUProbe.cpp)
    target_compile_definitions(GenerativeModulationAUProbe PRIVATE MODULATION_ONLY=1)
    foreach(plugin GenerativePad Arranger)
      add_executable(${plugin}AUProbe Tests/${plugin}/AUProbe.cpp)
    endforeach()
    target_compile_definitions(GenerativePadAUProbe PRIVATE MODULATION_ONLY=0)
    foreach(plugin GenerativePad GenerativeModulation Arranger)
      target_link_libraries(${plugin}AUProbe PRIVATE
        "-framework AudioToolbox" "-framework CoreMIDI" "-framework CoreFoundation")
    endforeach()
  endif()
endif()
