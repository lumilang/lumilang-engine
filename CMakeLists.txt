# The LumiLang engine as one ESP-IDF component for any project: name this repository in your idf_component.yml
# (examples/esp-idf/hello). LUMILANG_STANDALONE: LVGL as its maker ships it, and the JSON reader built in.
set(LUMILANG_STANDALONE 1)
include("${CMAKE_CURRENT_LIST_DIR}/lumilang/ports/esp-idf/lumilang/CMakeLists.txt")
