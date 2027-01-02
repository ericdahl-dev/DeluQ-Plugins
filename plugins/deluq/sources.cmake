# DeluQ's sources, for the plugin and for the tests, which compile them too.
set(DELUQ_SHELL_SOURCES "${CMAKE_CURRENT_LIST_DIR}/DeluqShell.cpp")
set(DELUQ_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/DeluqAsked.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/DeluqEditor.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/DeluqFace.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/DeluqHelp.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/DeluqKnobs.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/DeluqModel.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/DeluqPen.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/DeluqPlugin.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/DeluqPresetList.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/DeluqWindow.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/DeluqWords.cpp"
)
# The synth screens of the Deluge's own synths: built and tested, but no part of the plugin yet
set(DELUQ_SCREEN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ModMatrixPanel.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/SynthEditor.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/SynthMainView.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/param_group_panel.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ui/arp_pattern_display.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ui/deluge_knob.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ui/deluge_look_and_feel.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ui/dx7_algo_scope.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ui/envelope_graph.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ui/filter_curve_display.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ui/fx_visualizers.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ui/lfo_graph.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ui/mod_source_pill.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ui/osc_wave_display.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ui/rgb_pad_button.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deluge_screens/ui/seven_seg_display.cpp"
)
# What makes the sound, behind DeluqEngine.h
set(DELUQ_ENGINE_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/firmware13/Firmware13.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/firmware13/Synth.cpp"
)
# Or, in a build of its own (DELUQ_BOARD_ENGINE), the board's engine
if(DELUQ_BOARD_ENGINE)
    set(DELUQ_ENGINE_SOURCES
        "${CMAKE_CURRENT_LIST_DIR}/board/Board.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/board/PlainSound.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/board/Playing.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/firmware13/Synth.cpp"
    )
endif()
