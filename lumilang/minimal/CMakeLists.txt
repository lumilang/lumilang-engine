# LumiLang-minimal (MEA-22): the LumiLang engine and the LVGL it needs, alone, in the smallest ESP-IDF program that runs them.
# tools/lumilangmin.py builds and measures it; LUMILANGMIN_PARTS 0 leaves every optional engine part out, 1 keeps them all.
cmake_minimum_required(VERSION 3.22)
list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../ports/esp-idf/lumilang" "${CMAKE_CURRENT_LIST_DIR}/../ports/esp-idf/lwjson")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(panel)   # the name the size tools read (panel.map, panel.elf)
include(${CMAKE_CURRENT_LIST_DIR}/../ports/esp-idf/firmware_root.cmake)
include(${LUMILANG_FIRMWARE_ROOT}/tools/ccache_namespace.cmake)
