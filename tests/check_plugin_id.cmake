# Fails if a built VST3 no longer has the class ID that DAW projects refer to.
# Usage: cmake -DBUNDLE=<Plugin.vst3> -DEXPECTED_CID=<32 hex digits> -P check_plugin_id.cmake
set(info "${BUNDLE}/Contents/Resources/moduleinfo.json")
if(NOT EXISTS "${info}")
    message(FATAL_ERROR "Not found: ${info}")
endif()
file(READ "${info}" text)
if(NOT text MATCHES "\"CID\"[ \t]*:[ \t]*\"${EXPECTED_CID}\"")
    string(REGEX MATCHALL "\"CID\"[ \t]*:[ \t]*\"[0-9A-F]+\"" found "${text}")
    message(FATAL_ERROR "${BUNDLE} changed its plugin ID. DAW projects that use the plugin would no longer find it.\n"
                        "Expected ${EXPECTED_CID}, found: ${found}")
endif()
