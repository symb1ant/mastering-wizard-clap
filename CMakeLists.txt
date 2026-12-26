# SPDX-License-Identifier: AGPL-3.0-or-later
cmake_minimum_required(VERSION 3.25)

set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "" FORCE)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "")

project(MasteringWizard VERSION 1.1.0 LANGUAGES C CXX OBJC OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/CPM.cmake)

CPMAddPackage(
    NAME JUCE
    GITHUB_REPOSITORY juce-framework/JUCE
    GIT_TAG 8.0.15
)

CPMAddPackage(
    NAME clap-juce-extensions
    GITHUB_REPOSITORY free-audio/clap-juce-extensions
    GIT_TAG 3837f4a6ed2ab0ba46aba69ae5b7041c7c64ce74
    GIT_SUBMODULES "clap-libs/clap" "clap-libs/clap-helpers"
    EXCLUDE_FROM_ALL YES
)

CPMAddPackage(
    NAME Catch2
    GITHUB_REPOSITORY catchorg/Catch2
    VERSION 3.16.1
)

add_library(MasteringWizardDsp STATIC
    src/dsp/Equaliser.cpp
    src/dsp/Fft.cpp
    src/dsp/GlueCompressor.cpp
    src/dsp/MasteringChain.cpp
    src/dsp/LoudnessMeter.cpp
    src/dsp/PinkNoise.cpp
    src/dsp/ReferenceTruePeak.cpp
    src/dsp/SpectrumAccumulator.cpp
    src/dsp/TonalBalance.cpp
    src/dsp/TruePeakDetector.cpp
    src/dsp/TruePeakLimiter.cpp
    src/wizard/LearnCompletion.cpp
    src/wizard/Suggestions.cpp
)

target_include_directories(MasteringWizardDsp
    PUBLIC
        src
)

target_compile_features(MasteringWizardDsp PUBLIC cxx_std_20)
target_compile_options(MasteringWizardDsp PRIVATE $<$<CONFIG:Debug>:-O2>)

target_link_libraries(MasteringWizardDsp
    PRIVATE
        juce::juce_recommended_warning_flags
)

juce_add_binary_data(MasteringWizardAssets
    HEADER_NAME MasteringWizardAssets.h
    NAMESPACE MasteringWizardAssets
    SOURCES
        resources/fonts/Inter-Regular.ttf
        resources/fonts/Inter-Medium.ttf
        resources/fonts/Inter-SemiBold.ttf
        resources/fonts/SpaceGrotesk-SemiBold.ttf
        resources/fonts/SpaceGrotesk-Bold.ttf
        resources/fonts/JetBrainsMono-Regular.ttf
        resources/fonts/JetBrainsMono-SemiBold.ttf
        resources/logo-small.svg
)

juce_add_plugin(MasteringWizard
    PRODUCT_NAME "Mastering Wizard"
    COMPANY_NAME "Symbiant Music"
    COMPANY_COPYRIGHT "© 2026 symb1ant. Licensed under the GNU AGPL v3 or later."
    BUNDLE_ID "com.symbiantmusic.masteringwizard"
    PLUGIN_MANUFACTURER_CODE Symb
    PLUGIN_CODE MsWz
    FORMATS Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Mastering Wizard needs audio input access to process sound from your interface in the standalone app."
)

target_sources(MasteringWizard
    PRIVATE
        src/PluginEditor.cpp
        src/ui/AboutOverlay.cpp
        src/ui/Chrome.cpp
        src/ui/Pages.cpp
        src/ui/Theme.cpp
        src/ui/Widgets.cpp
        src/ui/WizardLookAndFeel.cpp
        src/analysis/TonalAnalyser.cpp
        src/PluginProcessor.cpp
)

target_include_directories(MasteringWizard
    PUBLIC
        src
)

target_compile_definitions(MasteringWizard
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_FLAC=0
        JUCE_USE_OGGVORBIS=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(MasteringWizard
    PUBLIC
        MasteringWizardDsp
        MasteringWizardAssets
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
    PRIVATE
        juce::juce_recommended_warning_flags
)

clap_juce_extensions_plugin(
    TARGET MasteringWizard
    CLAP_ID "com.symbiantmusic.mastering-wizard"
    CLAP_FEATURES audio-effect mastering stereo
)

set(MW_APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/AppIcon.icon")
add_custom_command(TARGET MasteringWizard_Standalone POST_BUILD
    COMMAND xcrun actool "${MW_APP_ICON}"
        --compile "$<TARGET_BUNDLE_CONTENT_DIR:MasteringWizard_Standalone>/Resources"
        --output-format human-readable-text
        --output-partial-info-plist "${CMAKE_CURRENT_BINARY_DIR}/AppIconInfo.plist"
        --app-icon AppIcon --include-all-app-icons
        --target-device mac --platform macosx --minimum-deployment-target 12.0
    COMMAND sh -c "P=\"$1/Info.plist\"; /usr/libexec/PlistBuddy -c 'Set :CFBundleIconFile AppIcon' \"$P\"; /usr/libexec/PlistBuddy -c 'Set :CFBundleIconName AppIcon' \"$P\" || /usr/libexec/PlistBuddy -c 'Add :CFBundleIconName string AppIcon' \"$P\"" _
        "$<TARGET_BUNDLE_CONTENT_DIR:MasteringWizard_Standalone>"
    COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:MasteringWizard_Standalone>"
    COMMENT "Compiling app icon"
    VERBATIM
)

set(MW_CLAP_INSTALL_DIR "$ENV{HOME}/Library/Audio/Plug-Ins/CLAP")
set(MW_CLAP_INSTALL_PATH "${MW_CLAP_INSTALL_DIR}/Mastering Wizard.clap")

add_custom_command(TARGET MasteringWizard_CLAP POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${MW_CLAP_INSTALL_DIR}"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${MW_CLAP_INSTALL_PATH}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "$<TARGET_BUNDLE_DIR:MasteringWizard_CLAP>" "${MW_CLAP_INSTALL_PATH}"
    COMMENT "Copying Mastering Wizard.clap to ${MW_CLAP_INSTALL_DIR}"
    VERBATIM
)

enable_testing()
add_subdirectory(tests)
add_subdirectory(tools/render)
add_subdirectory(tools/gen)
add_subdirectory(tools/snapshot)
