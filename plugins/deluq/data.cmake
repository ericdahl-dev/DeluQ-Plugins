# What comes in the plugin as files: for DeluQ and for the build with the board's engine (board/CMakeLists.txt).
file(GLOB deluq_PRESETS CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/presets/*.XML")
juce_add_binary_data(DeluqPresets NAMESPACE deluq_presets HEADER_NAME DeluqPresets.h SOURCES ${deluq_PRESETS})
set_target_properties(DeluqPresets PROPERTIES POSITION_INDEPENDENT_CODE ON)

# The window's fonts, under the SIL Open Font License (fonts/OFL-*.txt)
file(GLOB deluq_FONTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/fonts/*.ttf")
juce_add_binary_data(DeluqFonts NAMESPACE deluq_fonts HEADER_NAME DeluqFonts.h SOURCES ${deluq_FONTS})
set_target_properties(DeluqFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)
