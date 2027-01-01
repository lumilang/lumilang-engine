# The LumiLang engine's sources, relative to this directory: the one list every build of the engine reads
# (panel/main/CMakeLists.txt, plugin/host/harness.py engine_sources()). Only quoted names inside the set().
set(LUMILANG_ENGINE_SRCS
    "lumilang.c" "luminode.c" "luminode_merge.c" "lumibundle.c" "lumilazy.c" "lumilang_dump.c" "generated/lumilang_words.c" "generated/lumilang_value.c"
    "theme/lumilang_theme.c" "theme/lumilang_motion.c" "theme/lumilang_route.c" "theme/lumilang_fonts.c" "theme/lumilang_glyph.c" "theme/symbols_14.c"
    "theme/hearth_display_62.c" "theme/hearth_numeral_44.c" "theme/hearth_title_22.c" "theme/hearth_body_17.c"
    "theme/hearth_label_14.c" "theme/hearth_caption_12.c" "theme/icons_regular_24.c" "theme/icons_fill_24.c"
    "theme/mono_d_display_64.c" "theme/mono_d_numeral_32.c" "theme/mono_d_title_22.c" "theme/mono_d_body_18.c"
    "theme/mono_d_label_14.c" "theme/mono_d_caption_12.c")
set(LUMILANG_ENGINE_DIR "${CMAKE_CURRENT_LIST_DIR}")
