# The LumiLang engine and its ESP-IDF port as one component, `lumilang`: an integration REQUIRES it and sees lumilang/include
# alone. The engine's sources are lumilang/engine/sources.cmake's list. @req FMT-12
set(lumilang_dir "${CMAKE_CURRENT_LIST_DIR}/../../..")
include("${lumilang_dir}/engine/sources.cmake")
list(TRANSFORM LUMILANG_ENGINE_SRCS PREPEND "${LUMILANG_ENGINE_DIR}/" OUTPUT_VARIABLE lumilang_sources)

# MaJerle/lwjson, luminode.c's stream parser, at lumilang/engine/deps/lwjson.json's pin (REG-7).
include("${lumilang_dir}/../tools/fetchdep.cmake")
fetchdep("${LUMILANG_ENGINE_DIR}/deps/lwjson.json")

idf_component_register(SRCS ${lumilang_sources} "${CMAKE_CURRENT_LIST_DIR}/../lumilang_port_esp.c"
                            "${CMAKE_CURRENT_LIST_DIR}/../lumibundle_esp.c"
                       INCLUDE_DIRS "${lumilang_dir}/include" "${LUMILANG_ENGINE_DIR}/generated"
                       PRIV_INCLUDE_DIRS "${LUMILANG_ENGINE_DIR}" "${CMAKE_CURRENT_LIST_DIR}/.."
                                         "${lwjson_SOURCE_DIR}/lwjson/src/include"
                       REQUIRES lvgl
                       PRIV_REQUIRES heap freertos log esp_common esp_rom mbedtls)

# The port logs through ESP_LOGx itself, numbered (lumilang_port_esp_config.h).
target_compile_definitions(${COMPONENT_LIB} PRIVATE "LUMILANG_PORT_CONFIG=\"lumilang_port_esp_config.h\"")

# An esp32s3 fuses a float a*b+c into one rounding (madd.s), a host and an esp32c3 round twice: unfused, an
# expression and a polygon edge come out the same on the glass as in a host render. @req UI-42
# A board built -O2 keeps it for what a frame or a drag step runs and builds the rest of lumilang.c -Os (LUMILANG_LEAN).
if(CONFIG_COMPILER_OPTIMIZATION_PERF)
    set_source_files_properties("${LUMILANG_ENGINE_DIR}/lumilang.c" PROPERTIES COMPILE_OPTIONS "-ffp-contract=off;-DLUMILANG_LEAN")
else()
    set_source_files_properties("${LUMILANG_ENGINE_DIR}/lumilang.c" PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()

# tools/lumilangdump's seams (UI-65), only where plugc passes -DPANEL_DEBUG_DUMP=ON: never a production image.
if(PANEL_DEBUG_DUMP)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LUMILANG_DEBUG_HOOKS=1)
endif()

# The 3D structures spike (BSP order, covered rows, small faces): compiled out unless -DLUMILANG_S3_SPIKE=ON or
# LUMILANG_S3_SPIKE=1 in the environment, an experiment image; PUBLIC so a bench's app_main can set its flags.
if(LUMILANG_S3_SPIKE OR "$ENV{LUMILANG_S3_SPIKE}" STREQUAL "1")
    target_compile_definitions(${COMPONENT_LIB} PUBLIC LUMILANG_S3_SPIKE=1)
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
