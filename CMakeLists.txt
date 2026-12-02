# FireStarter Bridge — JUCE 8 plugin project
# A small VST3 + Standalone whose only job is to read the host's
# tempo / playhead / transport and broadcast it on localhost UDP,
# where the FireStarter app listens and locks its DAW tempo and
# Session grid to the host's bars. Audio passes through untouched;
# the editor is a native status readout (no WebView — the library
# lives in the app, this plugin is the bridge).
#
# Repo layout: THIS folder is the repo root. See README.md for the
# one-time setup (the workflow file is pasted once, like Harmony).

cmake_minimum_required(VERSION 3.22)

project(FireStarterBridge VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# JUCE 8 (pinned — same line as the Harmony Web plugin)
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.12
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------------------
# Icon: travels the repo as icon-png.b64.txt (binaries can't ride the
# git push channel) — decode to icon.png before juce_add_plugin, with
# the verified pattern from the Harmony build (Python checked, then a
# PowerShell fallback, then a LOUD failure — never a silent miss).
# ICON input must be a PNG: juceaide generates the .ico from it.
# ---------------------------------------------------------------------------
if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/icon-png.b64.txt"
   AND NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/icon.png")
    set(_fs_icon_ok FALSE)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        execute_process(COMMAND "${Python3_EXECUTABLE}" -c
            "import base64; open(r'${CMAKE_CURRENT_SOURCE_DIR}/icon.png','wb').write(base64.b64decode(open(r'${CMAKE_CURRENT_SOURCE_DIR}/icon-png.b64.txt').read()))"
            RESULT_VARIABLE _fs_icon_rc ERROR_QUIET)
        if(_fs_icon_rc EQUAL 0 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/icon.png")
            set(_fs_icon_ok TRUE)
        endif()
    endif()
    if(NOT _fs_icon_ok)
        execute_process(COMMAND powershell -NoProfile -ExecutionPolicy Bypass -Command
            "[IO.File]::WriteAllBytes('${CMAKE_CURRENT_SOURCE_DIR}/icon.png', [Convert]::FromBase64String([IO.File]::ReadAllText('${CMAKE_CURRENT_SOURCE_DIR}/icon-png.b64.txt')))"
            RESULT_VARIABLE _fs_icon_rc2 ERROR_QUIET)
    endif()
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/icon.png")
        message(FATAL_ERROR "FireStarterBridge: icon.png decode failed (icon-png.b64.txt)")
    endif()
endif()

juce_add_plugin(FireStarterBridge
    ICON_BIG                    icon.png
    ICON_SMALL                  icon.png
    COMPANY_NAME                "Nolanding Music"
    BUNDLE_ID                   com.nolandingmusic.firestarterbridge
    PLUGIN_MANUFACTURER_CODE    Nola
    PLUGIN_CODE                 FrSt
    FORMATS                     VST3 Standalone
    PRODUCT_NAME                "FireStarter Bridge"
    DESCRIPTION                 "FireStarter DAW bridge — host tempo/playhead link for the FireStarter app"
    IS_SYNTH                    TRUE
    IS_MIDI_EFFECT              FALSE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    NEEDS_WEB_BROWSER           FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES             "Instrument"
    COPY_PLUGIN_AFTER_BUILD     FALSE
)

juce_generate_juce_header(FireStarterBridge)

target_sources(FireStarterBridge PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_compile_definitions(FireStarterBridge PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(FireStarterBridge PRIVATE
    juce::juce_audio_utils
    juce::juce_gui_basics
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)
