cmake_minimum_required(VERSION 3.22)
project(Gravity VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(GRAVITY_BUILD_PLUGIN "Compilar el plugin VST3 (necesita JUCE)" ON)
option(GRAVITY_BUILD_TESTS  "Compilar el test del motor" ON)

# ---- motor (C++ puro, sin JUCE) ----------------------------------------
add_library(gravity_engine STATIC
    engine/analysis.cpp engine/separate.cpp engine/extract.cpp engine/render.cpp engine/synth.cpp)
target_include_directories(gravity_engine PUBLIC engine)
if(MSVC)
    target_compile_options(gravity_engine PRIVATE /O2 /fp:precise /W3 /utf-8)
else()
    target_compile_options(gravity_engine PRIVATE -O2 -Wall -Wextra)
endif()

if(GRAVITY_BUILD_TESTS)
    add_executable(gravity_engine_test tests/engine_test.cpp)
    target_link_libraries(gravity_engine_test PRIVATE gravity_engine)
endif()

# ---- plugin -------------------------------------------------------------
if(GRAVITY_BUILD_PLUGIN)
    include(FetchContent)
    set(GRAVITY_JUCE_TAG "8.0.8" CACHE STRING "Version (tag) de JUCE")
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG ${GRAVITY_JUCE_TAG}
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)

    juce_add_plugin(Gravity
        COMPANY_NAME "Gravity"
        PLUGIN_MANUFACTURER_CODE Grvt
        PLUGIN_CODE Grv1
        FORMATS VST3 Standalone
        PRODUCT_NAME "Gravity"
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        VST3_CATEGORIES Instrument Synth
        COPY_PLUGIN_AFTER_BUILD FALSE)

    target_sources(Gravity PRIVATE src/PluginProcessor.cpp src/PluginEditor.cpp)

    # Fuentes graffiti opcionales: assets/fonts/TitanOne.ttf y LilitaOne.ttf
    set(_fonts ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/TitanOne.ttf ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LilitaOne.ttf)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/TitanOne.ttf AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LilitaOne.ttf)
        juce_add_binary_data(GravityFonts SOURCES ${_fonts})
        target_link_libraries(Gravity PRIVATE GravityFonts)
        target_compile_definitions(Gravity PRIVATE GRAVITY_HAS_FONTS=1)
    else()
        message(STATUS "Gravity: sin fuentes en assets/fonts, se usara una tipografia del sistema")
        target_compile_definitions(Gravity PRIVATE GRAVITY_HAS_FONTS=0)
    endif()

    target_compile_definitions(Gravity PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_USE_MP3AUDIOFORMAT=1)
    target_link_libraries(Gravity PRIVATE
        gravity_engine
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    if(MSVC)
        target_compile_options(Gravity PRIVATE /utf-8)
    endif()
endif()
