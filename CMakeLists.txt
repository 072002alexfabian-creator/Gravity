cmake_minimum_required(VERSION 3.22)
project(BobBass VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(JUCE_DIR_PATH "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" CACHE PATH "Carpeta de JUCE")
add_subdirectory(${JUCE_DIR_PATH} juce)

juce_add_plugin(BobBass
    PRODUCT_NAME "New Bass"
    COMPANY_NAME "Bob Audio"
    PLUGIN_MANUFACTURER_CODE Boba
    PLUGIN_CODE Bbs1
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE   # para escribir nombres y numeros en el DAW
    VST3_CATEGORIES Instrument Synth)

target_sources(BobBass PRIVATE src/Plugin.cpp)
juce_add_binary_data(BobFonts SOURCES fonts/D-DINCondensed-Bold.ttf)
set_target_properties(BobFonts PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
target_compile_definitions(BobBass PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_MODAL_LOOPS_PERMITTED=$<BOOL:${BOB_TESTS}>)
target_link_libraries(BobBass PRIVATE BobFonts juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags)

option(BOB_TESTS "Compilar la prueba" OFF)
if(BOB_TESTS)
    add_executable(bobtest tests/test.cpp)
    target_link_libraries(bobtest PRIVATE BobBass juce::juce_audio_utils)
endif()
