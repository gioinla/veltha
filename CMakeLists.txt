cmake_minimum_required(VERSION 3.22)

# Universal binary (Apple Silicon + Intel) — must be set before project()
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

project(Veltha VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use a local JUCE checkout with -DJUCE_PATH=/path/to/JUCE, otherwise fetch it.
if(DEFINED JUCE_PATH)
    add_subdirectory(${JUCE_PATH} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(VELTHA_FORMATS AU VST3 Standalone)
else()
    set(VELTHA_FORMATS VST3 Standalone)
endif()

# Two flavours from one codebase:
#   Veltha     - instrument: goes on a MIDI / instrument track
#   Veltha FX  - effect: goes on an AUDIO track, passes that track's audio through
#                and adds the sounds you place at the playhead
function(veltha_add_plugin target)
    cmake_parse_arguments(V "" "NAME;CODE;FX" "" ${ARGN})
    if(V_FX)
        set(synth FALSE)
        set(au_type kAudioUnitType_MusicEffect)
        set(vst3_cat Fx Sampler)
    else()
        set(synth TRUE)
        set(au_type kAudioUnitType_MusicDevice)
        set(vst3_cat Instrument Sampler)
    endif()

    juce_add_plugin(${target}
        COMPANY_NAME "Veltha"
        BUNDLE_ID com.veltha.${target}
        PLUGIN_MANUFACTURER_CODE Vlth
        PLUGIN_CODE ${V_CODE}
        FORMATS ${VELTHA_FORMATS}
        PRODUCT_NAME "${V_NAME}"
        IS_SYNTH ${synth}
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        AU_MAIN_TYPE ${au_type}
        VST3_CATEGORIES ${vst3_cat}
        COPY_PLUGIN_AFTER_BUILD TRUE)

    target_sources(${target} PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/SoundLibrary.cpp
        Source/PitchDetector.cpp
        Source/HostProfile.cpp
        Source/Spatializer.cpp)

    if(APPLE)
        target_link_libraries(${target} PRIVATE "-framework AudioToolbox")
    endif()

    target_compile_definitions(${target} PUBLIC
        VELTHA_FX=$<BOOL:${V_FX}>
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(${target}
        PRIVATE
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endfunction()

veltha_add_plugin(Veltha   NAME "Veltha"    CODE Vsnd FX OFF)
veltha_add_plugin(VelthaFX NAME "Veltha FX" CODE Vsfx FX ON)
