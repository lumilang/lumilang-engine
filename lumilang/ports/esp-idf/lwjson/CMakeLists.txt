# One LwJSON for luminode.c and json_stream: a patch to deps/lwjson.json changes the firmware's JSON reader too.
include("${CMAKE_CURRENT_LIST_DIR}/../firmware_root.cmake")
include("${LUMILANG_FIRMWARE_ROOT}/tools/fetchdep.cmake")
fetchdep("${CMAKE_CURRENT_LIST_DIR}/../../../engine/deps/lwjson.json")

idf_component_register(SRCS "${lwjson_SOURCE_DIR}/lwjson/src/lwjson/lwjson_stream.c"
                       INCLUDE_DIRS "${lwjson_SOURCE_DIR}/lwjson/src/include")
