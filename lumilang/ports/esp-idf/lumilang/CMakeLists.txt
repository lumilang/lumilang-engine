# The LumiLang engine and its ESP-IDF port as one component, `lumilang`: an integration REQUIRES it and sees lumilang/include
# alone. The engine's sources are lumilang/engine/sources.cmake's list. @req FMT-12
set(lumilang_dir "${CMAKE_CURRENT_LIST_DIR}/../../..")
include("${lumilang_dir}/engine/sources.cmake")
list(TRANSFORM LUMILANG_ENGINE_SRCS PREPEND "${LUMILANG_ENGINE_DIR}/" OUTPUT_VARIABLE lumilang_sources)

# @req UI-96. Whether an image can drive e-paper glass: PANEL_EPAPER 1, every image this repo ships, carries the grey, mono
# and palette classes; 0, a build for colour glass alone, derives every class as colour and leaves out what only e-paper
# draws (LUMILANG_EPAPER), the 1-bit faces among it. The shell's PANEL_EPAPER wins over the image class's
# (plugin/targets.json `defines`); else 1.
if(DEFINED ENV{PANEL_EPAPER})
    set(lumilang_epaper "$ENV{PANEL_EPAPER}")
elseif(DEFINED PANEL_EPAPER)
    set(lumilang_epaper "${PANEL_EPAPER}")
elseif(LUMILANG_STANDALONE AND NOT CMAKE_BUILD_EARLY_EXPANSION AND NOT CONFIG_LUMILANG_EPAPER)
    set(lumilang_epaper 0)
else()
    set(lumilang_epaper 1)
endif()
if(NOT lumilang_epaper MATCHES "^[01]$")
    message(FATAL_ERROR "lumilang: PANEL_EPAPER=${lumilang_epaper} is neither 0 nor 1")
endif()
if(NOT lumilang_epaper)
    if(DEFINED ENV{PANEL_MONO_FACES})
        message(FATAL_ERROR "lumilang: PANEL_MONO_FACES picks e-paper faces, which PANEL_EPAPER=0 leaves out")
    endif()
    list(FILTER lumilang_sources EXCLUDE REGEX "/theme/mono_d_[a-z_0-9]+\\.c$")
endif()

# In anybody's project (the repository's CMakeLists.txt sets LUMILANG_STANDALONE) one component holds all: LVGL is unpatched
# (lumilang_lvgl_stock.c), and LwJSON is fetched here at its pin. In the firmware it is ../lwjson, which json_stream shares.
set(lumilang_json lwjson)
if(LUMILANG_STANDALONE)
    set(lumilang_json "")
    list(APPEND lumilang_sources "${CMAKE_CURRENT_LIST_DIR}/../lumilang_lvgl_stock.c")
    set(lumilang_private_includes "${lumilang_dir}/../host/lvhook")
    if(NOT CMAKE_BUILD_EARLY_EXPANSION)
        idf_build_get_property(python PYTHON)
        if(CONFIG_LUMILANG_LETTERS)   # the faces with these letters alone, in place of the whole ones
            set(lumilang_cut "${CMAKE_CURRENT_BINARY_DIR}/faces")
            execute_process(COMMAND ${python} "${LUMILANG_ENGINE_DIR}/theme/fontcut.py" "${lumilang_cut}" "${CONFIG_LUMILANG_LETTERS}"
                            COMMAND_ERROR_IS_FATAL ANY)
            list(TRANSFORM lumilang_sources REPLACE ".*/theme/((hearth|icons|symbols)_[a-z_0-9]+\\.c)$" "${lumilang_cut}/\\1")
            list(APPEND lumilang_private_includes "${LUMILANG_ENGINE_DIR}/theme")
        endif()
        execute_process(COMMAND ${CMAKE_COMMAND} -E env "FETCHDEP_CACHE=${CMAKE_BINARY_DIR}/lumilang-deps"
                                ${python} "${lumilang_dir}/../tools/fetchdep.py" "${LUMILANG_ENGINE_DIR}/deps/lwjson.json"
                        OUTPUT_VARIABLE lwjson_dir OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE lwjson_failed)
        if(lwjson_failed)
            message(FATAL_ERROR "lumilang: LwJSON could not be fetched (above); the first build needs the network")
        endif()
        list(APPEND lumilang_sources "${lwjson_dir}/lwjson/src/lwjson/lwjson_stream.c")
        list(APPEND lumilang_private_includes "${lwjson_dir}/lwjson/src/include")
    endif()
endif()

idf_component_register(SRCS ${lumilang_sources} "${CMAKE_CURRENT_LIST_DIR}/../lumilang_port_esp.c"
                            "${CMAKE_CURRENT_LIST_DIR}/../lumibundle_esp.c"
                       INCLUDE_DIRS "${lumilang_dir}/include" "${LUMILANG_ENGINE_DIR}/generated"
                       PRIV_INCLUDE_DIRS "${LUMILANG_ENGINE_DIR}" "${CMAKE_CURRENT_LIST_DIR}/.." ${lumilang_private_includes}
                       REQUIRES lvgl
                       PRIV_REQUIRES heap freertos log esp_common esp_rom mbedtls ${lumilang_json})

# Padding stays unset in an initialiser, as C has it (ESP-IDF sets =all): a type compared whole holds none (tools/paddingcheck.py).
if(CMAKE_C_COMPILER_ID STREQUAL "GNU" AND CMAKE_C_COMPILER_VERSION VERSION_GREATER_EQUAL 15)
    target_compile_options(${COMPONENT_LIB} PRIVATE -fzero-init-padding-bits=standard)
endif()
# lumiv_t's field order differs by target (lumilang_internal.h): a positional initialiser of it fails the build.
target_compile_options(${COMPONENT_LIB} PRIVATE -Werror=designated-init)

# The engine's log lines end in lumilang_port_log(), which prints the ESP_LOGx line; numbered (lumilang_port_esp_config.h).
target_compile_definitions(${COMPONENT_LIB} PRIVATE "LUMILANG_PORT_CONFIG=\"lumilang_port_esp_config.h\"")
target_compile_definitions(${COMPONENT_LIB} PRIVATE LUMILANG_FACE_MONTSERRAT_14=0)   # symbols_14 holds what a text would ask it for
if(LUMILANG_STANDALONE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LUMILANG_LOG_NUMBERED=0)   # messages in words: no tool to look a number up
endif()

# An esp32s3 fuses a float a*b+c into one rounding (madd.s), a host and an esp32c3 round twice: unfused, an
# expression and a polygon edge come out the same on the glass as in a host render. @req UI-42
# A board built -O2 keeps it for what a frame or a drag step runs and builds the rest of lumilang.c -Os (LUMILANG_LEAN).
if(CONFIG_COMPILER_OPTIMIZATION_PERF)
    set_source_files_properties("${LUMILANG_ENGINE_DIR}/lumilang.c" PROPERTIES COMPILE_OPTIONS "-ffp-contract=off;-DLUMILANG_LEAN")
else()
    set_source_files_properties("${LUMILANG_ENGINE_DIR}/lumilang.c" PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()

# @req UI-134. What an image draws of a fill: PANEL_FILL 0 none, 1 ramps (radial, a middle stop, dither, grain), 2 also the
# conic ramp and the patterns. An esp32c3 builds 1; the announce's caps say which, and lumilangcheck refuses what is missing.
if(DEFINED ENV{PANEL_FILL})
    set(lumilang_fill "$ENV{PANEL_FILL}")
elseif(LUMILANG_STANDALONE)
    set(lumilang_fill "${CONFIG_LUMILANG_FILL}")
elseif(IDF_TARGET STREQUAL "esp32c3")
    set(lumilang_fill 1)
else()
    set(lumilang_fill 2)
endif()
if(NOT lumilang_fill MATCHES "^[012]$")
    message(FATAL_ERROR "lumilang: PANEL_FILL=${lumilang_fill} is none of 0 1 2")
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE LUMILANG_FILL=${lumilang_fill} LUMILANG_LAZY=0)   # DEV-36: no panel loads a bundle yet

if(NOT DEFINED ENV{LUMILANG_PARTS} AND CONFIG_LUMILANG_PARTS)
    set(ENV{LUMILANG_PARTS} "${CONFIG_LUMILANG_PARTS}")
endif()

# @req UI-94. Whether an image builds `cache`: its copies live in external RAM alone (lumilang_port_cache_policy()), so an image whose
# sdkconfig has none (CONFIG_SPIRAM unset: the esp32c3, the 4 MB classes) leaves the part out, as LUMILANG_MINIMAL does (UI-208).
if(CONFIG_SPIRAM AND NOT " $ENV{LUMILANG_PARTS} " MATCHES " LUMILANG_MINIMAL=1 ")
    set(lumilang_cache 1)
else()
    set(lumilang_cache 0)
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE LUMILANG_CACHE=${lumilang_cache})

# @req MEA-20. paint_meter.h reads no sdkconfig.h (CI-56): the bench's CONFIG_PAINT_METER reaches it, and the bench's own file, from here.
if(CONFIG_PAINT_METER)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC CONFIG_PAINT_METER=1)
endif()

# @req UI-137. Whether an image draws shadows: PANEL_SHADOW 1 yes, 0 no shadow code, and a document stating one is
# refused. The shell's PANEL_SHADOW wins over the image class's (plugin/targets.json `defines`); else 1.
if(DEFINED ENV{PANEL_SHADOW})
    set(lumilang_shadow "$ENV{PANEL_SHADOW}")
elseif(DEFINED PANEL_SHADOW)
    set(lumilang_shadow "${PANEL_SHADOW}")
elseif(LUMILANG_STANDALONE AND NOT CONFIG_LUMILANG_SHADOW)
    set(lumilang_shadow 0)
else()
    set(lumilang_shadow 1)
endif()
if(NOT lumilang_shadow MATCHES "^[01]$")
    message(FATAL_ERROR "lumilang: PANEL_SHADOW=${lumilang_shadow} is neither 0 nor 1")
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE LUMILANG_SHADOW=${lumilang_shadow})
# Whether an image builds the scroll option `overscroll: bounce` (an elastic end and a coasting flick). The shell's PANEL_OVERSCROLL wins over
# the image class's (plugin/targets.json `defines`); else 1. An image without it clamps every scroller, as the key's default does.
if(DEFINED ENV{PANEL_OVERSCROLL})
    set(lumilang_overscroll "$ENV{PANEL_OVERSCROLL}")
elseif(DEFINED PANEL_OVERSCROLL)
    set(lumilang_overscroll "${PANEL_OVERSCROLL}")
elseif(LUMILANG_STANDALONE AND NOT CONFIG_LUMILANG_OVERSCROLL)
    set(lumilang_overscroll 0)
else()
    set(lumilang_overscroll 1)
endif()
if(NOT lumilang_overscroll MATCHES "^[01]$")
    message(FATAL_ERROR "lumilang: PANEL_OVERSCROLL=${lumilang_overscroll} is neither 0 nor 1")
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE LUMILANG_OVERSCROLL=${lumilang_overscroll})
# @req UI-208. The parts a build leaves out (lumilang/engine/CLAUDE.md): LUMILANG_PARTS in the shell, a list such as
# "LUMILANG_MINIMAL=1 LUMILANG_SHAPES=1"; unset, as every shipped image is built, the engine keeps every part. The names a build
# may give are the header's `#ifndef LUMILANG_<PART>` lines, read here, so a new part needs no second list (lumilang/ports/esp-idf/test_parts_names.py).
if(DEFINED ENV{LUMILANG_PARTS})
    file(STRINGS "${LUMILANG_ENGINE_DIR}/lumilang_parts.h" lumilang_part_names REGEX "^#ifndef LUMILANG_[A-Z0-9_]+$")
    list(TRANSFORM lumilang_part_names REPLACE "^#ifndef " "")
    string(REPLACE " " ";" lumilang_parts "$ENV{LUMILANG_PARTS}")
    foreach(part IN LISTS lumilang_parts)
        string(REGEX REPLACE "=[01]$" "" part_name "${part}")
        if(part_name STREQUAL part OR NOT part_name IN_LIST lumilang_part_names)
            message(FATAL_ERROR "lumilang: LUMILANG_PARTS names '${part}', which is no flag of lumilang_parts.h set to 0 or 1")
        endif()
        target_compile_definitions(${COMPONENT_LIB} PRIVATE ${part})
    endforeach()
endif()
# The keys a node does not read are named and counted by host and browser builds only (LUMILANG_IGNORED_COUNT).
target_compile_definitions(${COMPONENT_LIB} PRIVATE LUMILANG_IGNORED_COUNT=0)

# @req UI-157. Every image is the records-only build (lumilang.h's default): a document drawn whole from LumiLang's node records or
# refused, counted (lumilang_records_refused()). PANEL_RECORDS, the shell's over the image class's (plugin/targets.json
# `defines`), may state 1; 0 asks for the object build, which is gone.
if(DEFINED ENV{PANEL_RECORDS})
    set(lumilang_records "$ENV{PANEL_RECORDS}")
elseif(DEFINED PANEL_RECORDS)
    set(lumilang_records "${PANEL_RECORDS}")
else()
    set(lumilang_records 1)
endif()
if(NOT lumilang_records STREQUAL "1")
    message(FATAL_ERROR "lumilang: PANEL_RECORDS=${lumilang_records}: every image is the records-only build (1), the object build (0) is gone")
endif()

target_compile_definitions(${COMPONENT_LIB} PRIVATE LUMILANG_EPAPER=${lumilang_epaper})
if(NOT lumilang_epaper)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LUMILANG_MONO_FACES=0)   # option T: the Hearth cut, no 1-bit face named
endif()

# tools/lumilangdump's seams (UI-65), only where plugc passes -DPANEL_DEBUG_DUMP=ON: never a production image.
if(PANEL_DEBUG_DUMP)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LUMILANG_DEBUG_HOOKS=1)
endif()
# @req MEA-12. The frame-timing stamps of lumilang_framebench.h are live only where plugc passes -DPANEL_FRAMEBENCH=<module>; PUBLIC, so the panel sees the same header.
if(PANEL_FRAMEBENCH)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC LUMILANG_FRAMEBENCH=1)
    # A module's `#define LUMILANG_FRAME_MODULE_READS 0x...u` keeps those stamps alone, so it must name every stamp the module reads.
    set(lumilang_frame_points 0)
    foreach(module IN LISTS PANEL_FRAMEBENCH)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${module}")
        file(STRINGS "${module}" lumilang_module_reads REGEX "^#define LUMILANG_FRAME_MODULE_READS 0x[0-9a-fA-F]+u")
        if(lumilang_module_reads MATCHES "(0x[0-9a-fA-F]+)u")
            math(EXPR lumilang_frame_points "${lumilang_frame_points} | ${CMAKE_MATCH_1}")
        else()
            set(lumilang_frame_points 0xffffffff)
            break()
        endif()
    endforeach()
    target_compile_definitions(${COMPONENT_LIB} PUBLIC "LUMILANG_FRAME_POINTS_READ=${lumilang_frame_points}u")
endif()
# @req LAB-13. The tree dump and TREE's answer, PUBLIC so ctrl_channel.c sees it; lumilangdump reads the dump, so it implies it.
if(PANEL_TREE_DUMP OR PANEL_DEBUG_DUMP)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC LUMILANG_TREE_DUMP=1)
else()
    target_compile_definitions(${COMPONENT_LIB} PUBLIC LUMILANG_TREE_DUMP=0)
endif()

# @req UI-96. A mono panel draws D (Terminus-DF, lumilang_fonts.h) by default; PANEL_MONO_FACES=T builds today's cut.
if(DEFINED ENV{PANEL_MONO_FACES})
    set(lumilang_mono_tags T D)
    list(FIND lumilang_mono_tags "$ENV{PANEL_MONO_FACES}" lumilang_mono_index)
    if(lumilang_mono_index LESS 0)
        message(FATAL_ERROR "lumilang: PANEL_MONO_FACES=$ENV{PANEL_MONO_FACES} is none of ${lumilang_mono_tags}")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LUMILANG_MONO_FACES=${lumilang_mono_index})
endif()

# @req UI-33. A records image builds no LVGL chart; PUBLIC, so every unit including lvgl.h agrees with LVGL's own objects.
# In anybody's project LVGL is theirs: its chart stays.
if(lumilang_records AND NOT LUMILANG_STANDALONE)
    idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
    target_compile_definitions(${lvgl_lib} PUBLIC LV_USE_CHART=0)
endif()

# LVGL's default face is the engine's label face, so an image links no Montserrat. In anybody's project LVGL is theirs: only
# where its sdkconfig asks for a face of one's own (LV_USE_CUSTOM_FONT_DEFAULT).
if(NOT LUMILANG_STANDALONE OR CONFIG_LV_USE_CUSTOM_FONT_DEFAULT)
    set(lumilang_default hearth_label_14)
    if(" $ENV{LUMILANG_PARTS} " MATCHES " LUMILANG_MINIMAL=1 ")
        set(lumilang_default hearth_caption_12)   # the one face every engine keeps
    endif()
    idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
    target_compile_definitions(${lvgl_lib} PUBLIC "LV_FONT_DEFAULT=&${lumilang_default}" "LV_FONT_CUSTOM_DECLARE=LV_FONT_DECLARE(${lumilang_default})")
endif()
