# SPDX-License-Identifier: AGPL-3.0-or-later
add_executable(MasteringWizardTests
    PluginProcessorTests.cpp
    RealtimeTests.cpp
    analysis/TonalAnalyserTests.cpp
    ui/EditorTests.cpp
    ui/ThemeTests.cpp
    dsp/Ebu3341Tests.cpp
    dsp/EqualiserTests.cpp
    dsp/FftTests.cpp
    dsp/GlueCompressorTests.cpp
    dsp/LoudnessMeterTests.cpp
    dsp/MasteringChainTests.cpp
    dsp/PinkNoiseTests.cpp
    dsp/ReferenceTruePeakTests.cpp
    dsp/SpectrumAccumulatorTests.cpp
    dsp/TonalBalanceTests.cpp
    dsp/TruePeakDetectorTests.cpp
    dsp/TruePeakLimiterTests.cpp
    util/LatestValueTests.cpp
    util/StereoFifoTests.cpp
    wizard/LearnCompletionTests.cpp
    wizard/WizardTests.cpp
)

target_link_libraries(MasteringWizardTests
    PRIVATE
        MasteringWizard
        MasteringWizardDsp
        Catch2::Catch2WithMain
        juce::juce_recommended_warning_flags
)

include(${Catch2_SOURCE_DIR}/extras/Catch.cmake)
catch_discover_tests(MasteringWizardTests PROPERTIES TIMEOUT 120)
