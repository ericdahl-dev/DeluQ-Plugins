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
# The screens of the Deluge's own synths: built and tested, but no part of the plugin yet
set(DELUQ_SCREEN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/../deluge_synth/ModMatrixPanel.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../deluge_synth/SynthEditor.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../deluge_synth/SynthMainView.cpp"
)
# What makes the sound, behind DeluqEngine.h. Another engine's folder would be chosen here.
set(DELUQ_ENGINE_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/firmware13/Firmware13.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/firmware13/Synth.cpp"
)
