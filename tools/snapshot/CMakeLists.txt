# SPDX-License-Identifier: AGPL-3.0-or-later
add_executable(snapshot
    Snapshot.cpp
)

target_link_libraries(snapshot
    PRIVATE
        MasteringWizard
        juce::juce_recommended_warning_flags
)
