# SPDX-License-Identifier: AGPL-3.0-or-later
juce_add_console_app(make_test_audio
    PRODUCT_NAME "make_test_audio"
)

target_sources(make_test_audio
    PRIVATE
        MakeTestAudio.cpp
)

target_compile_definitions(make_test_audio
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)

target_link_libraries(make_test_audio
    PRIVATE
        MasteringWizardDsp
        juce::juce_audio_formats
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
