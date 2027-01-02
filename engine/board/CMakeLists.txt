# The engine of DeluQ, the board, as far as a synth needs it: the firmware's own files at the commit in commit.txt, fetched and not kept
# here, with the few patches in patches/ and, for what is around a synth on the Deluge, the stand-ins in stand_ins/.
file(READ commit.txt BOARD_COMMIT)
string(STRIP "${BOARD_COMMIT}" BOARD_COMMIT)
set(BOARD_SOURCE "" CACHE PATH "A checkout of DeluQ at that commit, to take instead of fetching one")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS commit.txt patches/series)
if(NOT BOARD_SOURCE)
    FetchContent_Declare(board URL "https://github.com/ericdahl-dev/DeluQ/archive/${BOARD_COMMIT}.tar.gz" SOURCE_SUBDIR none)
    FetchContent_MakeAvailable(board)
    set(BOARD_SOURCE "${board_SOURCE_DIR}")
endif()
set(board "${CMAKE_CURRENT_BINARY_DIR}/patched")
execute_process(COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/patch.sh" "${BOARD_SOURCE}" "${board}" COMMAND_ERROR_IS_FATAL ANY)
set(firmware "${board}/deluge/src/deluge")

# The version, as DeluQ's own build gives it: a load converts a file from an older firmware by it
file(STRINGS "${board}/deluge/CMakeLists.txt" board_version REGEX "^ *VERSION [0-9]+\\.[0-9]+\\.[0-9]+")
string(REGEX MATCH "([0-9]+)\\.([0-9]+)\\.([0-9]+)" board_version "${board_version}")
block()
    set(PROJECT_VERSION "${board_version}")
    set(PROJECT_VERSION_MAJOR ${CMAKE_MATCH_1})
    set(PROJECT_VERSION_MINOR ${CMAKE_MATCH_2})
    set(PROJECT_VERSION_PATCH ${CMAKE_MATCH_3})
    set(BUILD_VERSION_STRING "c${PROJECT_VERSION}")
    set(BUILD_VERSION_STRING_SHORT "c${PROJECT_VERSION}")
    set(GIT_COMMIT_SHORT "host")
    configure_file(${firmware}/util/firmware_version.h.in version/util/firmware_version.h @ONLY)
    configure_file(${firmware}/version/version.h.in version/version.h @ONLY)
    configure_file(${firmware}/version/version.cpp.in version/version.cpp @ONLY)
endblock()

# The six synths, as the board builds them
add_subdirectory("${board}/deluge/hosted" hosted)
target_link_libraries(Fm18pEngine PRIVATE deluge_sanitizer_options)
target_compile_options(Fm18pEngine PRIVATE -fsigned-char -fwrapv) # as the normal plugin's are
set_target_properties(Fm18pEngine PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(APPLE)
    # Some of the engine's files use what GCC's library brings along with other headers, and Apple's doesn't
    target_compile_options(Fm18pEngine PUBLIC "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include \"${CMAKE_CURRENT_SOURCE_DIR}/stand_ins/mac/first.h\">")
    target_include_directories(Fm18pEngine SYSTEM PUBLIC stand_ins/mac)
endif()

file(STRINGS files.txt board_FILES REGEX "^[^#]")
list(TRANSFORM board_FILES PREPEND "${firmware}/")
add_library(BoardEngine STATIC ${board_FILES} "${CMAKE_CURRENT_BINARY_DIR}/version/version.cpp"
    stand_ins/files.cpp stand_ins/not_here.cpp stand_ins/per_plugin.cpp stand_ins/song.cpp)
# The stand-ins first: a header of the same name is taken from there
target_include_directories(BoardEngine SYSTEM PUBLIC
    stand_ins
    "${CMAKE_CURRENT_BINARY_DIR}/version"
    "${board}/deluge"
    "${board}/deluge/tests/unit/firmware/host"
    "${board}/deluge/src"
    "${firmware}"
    "${board}/deluge/src/NE10/inc"
    "${board}/deluge/src/lib"
    "${board}/deluge/src/OSLikeStuff"
    "${board}/deluge/src/fatfs"
    "${simde_SOURCE_DIR}/simde")
# As DeluQ builds it for the board (deluge/tests/unit/firmware/CMakeLists.txt); sync.cpp would take mocks there too
target_compile_definitions(BoardEngine PUBLIC IN_UNIT_TESTS=1 USE_TASK_MANAGER)
set_source_files_properties("${firmware}/model/sync.cpp" PROPERTIES COMPILE_OPTIONS -UIN_UNIT_TESTS)
if(DELUGE_VST_ENABLE_ASAN)
    # This one check of a pointer's class names every class there is, those too that aren't in this build
    set_property(SOURCE ${board_FILES} stand_ins/song.cpp stand_ins/files.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-sanitize=vptr)
endif()
# Signed char, and integers that wrap around, as the board's. No -ffast-math: DeluQ gives it for its board's processor alone, not when it is
# built for a computer. No multiplying and adding in one step, so that every computer's sums are the same.
target_compile_options(BoardEngine PUBLIC -fsigned-char -fwrapv PRIVATE -ffp-contract=off -w -ffunction-sections -fdata-sections)
target_link_libraries(BoardEngine PUBLIC Fm18pEngine argon etl::etl Microsoft.GSL::GSL PRIVATE deluge_sanitizer_options)
set_target_properties(BoardEngine PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_EXTENSIONS ON)
# What is never reached isn't linked, and so may lack what it would need
if(APPLE)
    target_link_options(BoardEngine INTERFACE -Wl,-dead_strip)
    # macOS makes one of the variables of a name that several plugins in a host show: a set's places (per_plugin.h) would be the first one's
    set_target_properties(BoardEngine Fm18pEngine PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
    # Clang puts a file's own variables into one without their names, which tests/board_engine/globals.py goes by
    target_compile_options(BoardEngine PRIVATE -mno-global-merge)
    target_compile_options(Fm18pEngine PRIVATE -mno-global-merge)
else()
    target_link_options(BoardEngine INTERFACE -Wl,--gc-sections)
endif()
