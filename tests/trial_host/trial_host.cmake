# The plugin trial's host of the built VST3 (trial_host.cpp)
add_executable(trial_host "${CMAKE_CURRENT_LIST_DIR}/trial_host.cpp")
target_compile_definitions(trial_host PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(trial_host PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags deluge_build_options)
target_compile_features(trial_host PRIVATE cxx_std_23)
