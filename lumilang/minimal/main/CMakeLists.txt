idf_component_register(SRCS "minimal_main.c" INCLUDE_DIRS "." PRIV_REQUIRES lvgl__lvgl lumilang esp_timer heap esp_hw_support
                       EMBED_TXTFILES "../minimal.lumi.json" "../minimal.state.json")

# The panel's LVGL wiring (panel/main/CMakeLists.txt): assert hook, patches, pool; every LUMILANG_LV_NO_ guard and capability off.
include("${CMAKE_CURRENT_LIST_DIR}/../../ports/esp-idf/firmware_root.cmake")
set(lvhook "${LUMILANG_FIRMWARE_ROOT}/panel/main/lvhook")
idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
idf_component_get_property(lvgl_dir lvgl__lvgl COMPONENT_DIR)
idf_build_get_property(python PYTHON)
target_compile_definitions(${lvgl_lib} PUBLIC LV_ASSERT_USE_CUSTOM_INCLUDE=1 "LV_ASSERT_CUSTOM_INCLUDE=\"lv_assert_hook.h\"")
target_include_directories(${lvgl_lib} PUBLIC "${lvhook}")
foreach(guard SHADOW BLUR TRIANGLE TILED_IMAGE FS CACHE_STORE LINE OBJECTS GRADIENT ARC UNREAD
              BLEND_MODES PREMUL_DEST A8_DEST RECOLOR IMAGE_CACHE SWAP_RGB565)
    target_compile_definitions(${lvgl_lib} PRIVATE LUMILANG_LV_NO_${guard}=1)
endforeach()
target_sources(${lvgl_lib} PRIVATE "${lvhook}/lv_assert_hook.c")
include("${lvhook}/lv_patched.cmake")
include("${lvhook}/lv_pool.cmake")
lv_patched(${lvgl_lib} ${lvgl_dir} ${python})
lv_pool(${lvgl_lib})
set(LV_OBJECT_SOURCES "/src/(core/lv_(obj|group)[a-z_]*|misc/lv_style[a-z_]*)[.]c$|/src/(indev|layouts|themes|widgets)/")
get_target_property(lvgl_srcs ${lvgl_lib} SOURCES)
list(FILTER lvgl_srcs EXCLUDE REGEX "${LV_OBJECT_SOURCES}")
set_property(TARGET ${lvgl_lib} PROPERTY SOURCES ${lvgl_srcs})
