# A plugin for tests, never shipped or released: DeluQ's shell, windows and presets with the board's own engine (../../../engine/board). Its
# name, codes and bundle ID are its own, so that no host takes it for DeluQ.
include(../data.cmake)
include(../sources.cmake)
juce_add_plugin(DeluqBoardForTests
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "DeluQ"
    BUNDLE_ID dev.ericdahl.deluq.tests.board
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Dluq
    PLUGIN_CODE Dlqb
    FORMATS VST3
    VST3_CATEGORIES "Instrument|Synth"
    PRODUCT_NAME "DeluqBoardForTests"
)
if(DELUGE_VST_ENABLE_ASAN) # as in engine/board
    set_property(SOURCE Board.cpp Playing.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-sanitize=vptr)
endif()
set(board_COMMON "${CMAKE_SOURCE_DIR}/common/block_resampler.cpp" "${CMAKE_SOURCE_DIR}/common/rate_converter.cpp")
target_sources(DeluqBoardForTests PRIVATE ${DELUQ_PLUGIN_SOURCES} ${DELUQ_SHELL_SOURCES} ${DELUQ_ENGINE_SOURCES} ${board_COMMON})
target_include_directories(DeluqBoardForTests PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/plugins/deluq)
target_compile_definitions(DeluqBoardForTests PUBLIC
    DELUQ_VERSION="${PROJECT_VERSION}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)
target_link_libraries(DeluqBoardForTests
    PRIVATE
        DeluqFonts
        DeluqPresets
        BoardEngine
        r8brain
        juce::juce_recommended_config_flags
        deluge_build_options
    PUBLIC
        juce::juce_audio_utils
)

include(${CMAKE_SOURCE_DIR}/tests/trial_host/trial_host.cmake)
add_subdirectory(${CMAKE_SOURCE_DIR}/tests/board_synth board_synth)

# What the audio thread may not do, and copies side by side
add_executable(board_engine_test
    "${CMAKE_SOURCE_DIR}/tests/board_engine/board_engine_test.cpp"
    "${CMAKE_SOURCE_DIR}/tests/rt_safety/rt_global_new_trap.cpp"
    "${CMAKE_SOURCE_DIR}/engine/host_shim/memory_shim.cpp"
    "${CMAKE_SOURCE_DIR}/plugins/deluq/DeluqPresetList.cpp"
    ${DELUQ_ENGINE_SOURCES} ${board_COMMON})
target_include_directories(board_engine_test PRIVATE ${CMAKE_SOURCE_DIR})
# For these two alone: engine/hosted, the older engine's synths, is in there too
set_source_files_properties("${CMAKE_SOURCE_DIR}/tests/rt_safety/rt_global_new_trap.cpp" "${CMAKE_SOURCE_DIR}/engine/host_shim/memory_shim.cpp"
    PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/engine")
target_compile_definitions(board_engine_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(board_engine_test PRIVATE DeluqPresets BoardEngine r8brain juce::juce_audio_basics
    juce::juce_recommended_config_flags deluge_build_options)
add_test(NAME "The board's engine: no memory on the audio thread, copies at once, refusals" COMMAND board_engine_test)

# A plain sound of the Deluge's own with its renders cut where the board's are
add_executable(cuts "${CMAKE_SOURCE_DIR}/tests/board_engine/cuts.cpp" Playing.cpp PlainSound.cpp)
target_include_directories(cuts PRIVATE ${CMAKE_SOURCE_DIR})
target_compile_definitions(cuts PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(cuts PRIVATE BoardEngine juce::juce_audio_basics juce::juce_recommended_config_flags deluge_build_options)

# How long it takes, beside the older engine (compare_time.py)
add_executable(engine_time "${CMAKE_SOURCE_DIR}/tests/board_engine/engine_time.cpp" "${CMAKE_SOURCE_DIR}/plugins/deluq/DeluqPresetList.cpp"
    ${DELUQ_ENGINE_SOURCES} ${board_COMMON})
target_include_directories(engine_time PRIVATE ${CMAKE_SOURCE_DIR})
target_compile_definitions(engine_time PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(engine_time PRIVATE DeluqPresets BoardEngine r8brain juce::juce_audio_basics
    juce::juce_recommended_config_flags deluge_build_options)
