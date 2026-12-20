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
if(CONFIG_LV_USE_CUSTOM_FONT_DEFAULT)   # sdkconfig.parts-off: LVGL's default face is hearth_caption_12, the engine's one face
    target_compile_definitions(${lvgl_lib} PUBLIC "LV_FONT_DEFAULT=&hearth_caption_12" "LV_FONT_CUSTOM_DECLARE=LV_FONT_DECLARE(hearth_caption_12)")
endif()
# @req UI-208. LVGL's mask-rectangle task leaves with the bar (LUMILANG_CONTROLS), its picture and layer drawing with every
# part that draws through them (the engine hears that guard too, and lumilang_parts.h refuses a part that needs it), and
# its draw-buffer copy with LUMILANG_DIRECT_DISPLAY, the one caller left (patch 0039).
set(minimal_guards SHADOW BLUR TRIANGLE TILED_IMAGE FS CACHE_STORE LINE OBJECTS GRADIENT ARC UNREAD
                   BLEND_MODES PREMUL_DEST A8_DEST RECOLOR IMAGE_CACHE SWAP_RGB565)
set(minimal_parts " $ENV{LUMILANG_PARTS} ")
if(minimal_parts MATCHES " LUMILANG_MINIMAL=1 " AND NOT minimal_parts MATCHES " LUMILANG_CONTROLS=1 ")
    list(APPEND minimal_guards MASK_RECT)
    if(NOT minimal_parts MATCHES " LUMILANG_(IMAGES|LOOK_SCALE)=1 ")
        list(APPEND minimal_guards PICTURES)
        idf_component_get_property(lumilang_lib lumilang COMPONENT_LIB)
        target_compile_definitions(${lumilang_lib} PRIVATE LUMILANG_LV_NO_PICTURES=1)
    endif()
endif()
if(minimal_parts MATCHES " LUMILANG_MINIMAL=1 " AND NOT minimal_parts MATCHES " LUMILANG_DIRECT_DISPLAY=1 ")
    list(APPEND minimal_guards BUF_COPY)
endif()
foreach(guard IN LISTS minimal_guards)
    target_compile_definitions(${lvgl_lib} PRIVATE LUMILANG_LV_NO_${guard}=1)
endforeach()
target_compile_definitions(${lvgl_lib} PRIVATE LUMILANG_LV_NO_STATIC_GLYPHS=1 LUMILANG_LV_NO_KERN_PAIRS=1 LUMILANG_LV_NO_ANIM_VSYNC=1)   # patch 0040, as every image
target_sources(${lvgl_lib} PRIVATE "${lvhook}/lv_assert_hook.c")
include("${lvhook}/lv_patched.cmake")
include("${lvhook}/lv_pool.cmake")
lv_patched(${lvgl_lib} ${lvgl_dir} ${python})
lv_pool(${lvgl_lib})
set(LV_OBJECT_SOURCES "/src/(core/lv_(obj|group)[a-z_]*|misc/lv_style[a-z_]*)[.]c$|/src/(indev|layouts|themes|widgets)/")
get_target_property(lvgl_srcs ${lvgl_lib} SOURCES)
list(FILTER lvgl_srcs EXCLUDE REGEX "${LV_OBJECT_SOURCES}")
set_property(TARGET ${lvgl_lib} PROPERTY SOURCES ${lvgl_srcs})
# The port also compiles with no log line kept (LOG_LOCAL_LEVEL 0), as a minimal image may be built: one object, never linked.
idf_component_get_property(lumilang_lib lumilang COMPONENT_LIB)
add_library(lumilang_port_silent OBJECT "${CMAKE_CURRENT_LIST_DIR}/../../ports/esp-idf/lumilang_port_esp.c")
target_link_libraries(lumilang_port_silent PRIVATE $<TARGET_PROPERTY:${lumilang_lib},LINK_LIBRARIES>)
target_include_directories(lumilang_port_silent PRIVATE $<TARGET_PROPERTY:${lumilang_lib},INCLUDE_DIRECTORIES>)
target_compile_options(lumilang_port_silent PRIVATE $<TARGET_PROPERTY:${lumilang_lib},COMPILE_OPTIONS>)
target_compile_definitions(lumilang_port_silent PRIVATE $<TARGET_PROPERTY:${lumilang_lib},COMPILE_DEFINITIONS> LOG_LOCAL_LEVEL=0)
