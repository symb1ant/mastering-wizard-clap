# SPDX-License-Identifier: AGPL-3.0-or-later
add_executable(render
    Render.cpp
)

target_link_libraries(render
    PRIVATE
        MasteringWizard
        MasteringWizardDsp
        juce::juce_audio_formats
        juce::juce_recommended_warning_flags
)
