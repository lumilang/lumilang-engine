/*******************************************************************************
 * Size: 12 px
 * Bpp: 1
 * Opts: tools/monofonts.py terminus:terminus-font-4.49.1/ter-u12n.bdf -r 0x20-0x7E,0xA0-0xFF,0x2013-0x2014,0x2018-0x201D,0x2022,0x2026,0x20AC,0x201E,0x1E9E --format lvgl (bdf, 1 bpp, unscaled)
 * Font: Terminus-DF, modified from Terminus Font 4.49.1 (adds U+1E9E), Copyright (C) 2020 Dimitar Toshkov Zhekov, SIL Open Font License 1.1; not the Reserved Font Name "Terminus Font"
 ******************************************************************************/

#include "lvgl.h"

static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+0020 " " */
    /* U+0021 "!" */
    0xfb,
    /* U+0022 "\"" */
    0xb6, 0x80,
    /* U+0023 "#" */
    0x52, 0xbe, 0xa5, 0x7d, 0x4a,
    /* U+0024 "$" */
    0x23, 0xab, 0x47, 0x16, 0xae, 0x20,
    /* U+0025 "%" */
    0x4a, 0xa5, 0x4, 0x20, 0xa5, 0x52,
    /* U+0026 "&" */
    0x22, 0x94, 0x46, 0xca, 0x4d,
    /* U+0027 "'" */
    0xe0,
    /* U+0028 "(" */
    0x2a, 0x49, 0x11,
    /* U+0029 ")" */
    0x88, 0x92, 0x54,
    /* U+002A "*" */
    0x51, 0x3e, 0x45, 0x0,
    /* U+002B "+" */
    0x21, 0x3e, 0x42, 0x0,
    /* U+002C "," */
    0x58,
    /* U+002D "-" */
    0xf8,
    /* U+002E "." */
    0xc0,
    /* U+002F "/" */
    0x11, 0x22, 0x44, 0x88,
    /* U+0030 "0" */
    0x74, 0x67, 0x5c, 0xc6, 0x2e,
    /* U+0031 "1" */
    0x59, 0x24, 0x97,
    /* U+0032 "2" */
    0x74, 0x62, 0x11, 0x11, 0x1f,
    /* U+0033 "3" */
    0x74, 0x42, 0x60, 0x86, 0x2e,
    /* U+0034 "4" */
    0x8, 0xca, 0x98, 0xfc, 0x21,
    /* U+0035 "5" */
    0xfc, 0x21, 0xe0, 0x86, 0x2e,
    /* U+0036 "6" */
    0x74, 0x21, 0xe8, 0xc6, 0x2e,
    /* U+0037 "7" */
    0xf8, 0x42, 0x21, 0x10, 0x84,
    /* U+0038 "8" */
    0x74, 0x62, 0xe8, 0xc6, 0x2e,
    /* U+0039 "9" */
    0x74, 0x63, 0x17, 0x84, 0x2e,
    /* U+003A ":" */
    0xcc,
    /* U+003B ";" */
    0x50, 0x58,
    /* U+003C "<" */
    0x12, 0x48, 0x42, 0x10,
    /* U+003D "=" */
    0xf8, 0x1, 0xf0,
    /* U+003E ">" */
    0x84, 0x21, 0x24, 0x80,
    /* U+003F "?" */
    0x74, 0x62, 0x22, 0x0, 0x84,
    /* U+0040 "@" */
    0x74, 0x67, 0x5a, 0xce, 0xf,
    /* U+0041 "A" */
    0x74, 0x63, 0x1f, 0xc6, 0x31,
    /* U+0042 "B" */
    0xf4, 0x63, 0xe8, 0xc6, 0x3e,
    /* U+0043 "C" */
    0x74, 0x61, 0x8, 0x42, 0x2e,
    /* U+0044 "D" */
    0xe4, 0xa3, 0x18, 0xc6, 0x5c,
    /* U+0045 "E" */
    0xfc, 0x21, 0xe8, 0x42, 0x1f,
    /* U+0046 "F" */
    0xfc, 0x21, 0xe8, 0x42, 0x10,
    /* U+0047 "G" */
    0x74, 0x61, 0xb, 0xc6, 0x2e,
    /* U+0048 "H" */
    0x8c, 0x63, 0xf8, 0xc6, 0x31,
    /* U+0049 "I" */
    0xe9, 0x24, 0x97,
    /* U+004A "J" */
    0x38, 0x84, 0x21, 0x4a, 0x4c,
    /* U+004B "K" */
    0x8c, 0xa9, 0x8c, 0x52, 0x51,
    /* U+004C "L" */
    0x84, 0x21, 0x8, 0x42, 0x1f,
    /* U+004D "M" */
    0x8e, 0xeb, 0x58, 0xc6, 0x31,
    /* U+004E "N" */
    0x8c, 0x73, 0x59, 0xc6, 0x31,
    /* U+004F "O" */
    0x74, 0x63, 0x18, 0xc6, 0x2e,
    /* U+0050 "P" */
    0xf4, 0x63, 0x1f, 0x42, 0x10,
    /* U+0051 "Q" */
    0x74, 0x63, 0x18, 0xc6, 0xae, 0x8,
    /* U+0052 "R" */
    0xf4, 0x63, 0x1f, 0x52, 0x51,
    /* U+0053 "S" */
    0x74, 0x60, 0xe0, 0x86, 0x2e,
    /* U+0054 "T" */
    0xf9, 0x8, 0x42, 0x10, 0x84,
    /* U+0055 "U" */
    0x8c, 0x63, 0x18, 0xc6, 0x2e,
    /* U+0056 "V" */
    0x8c, 0x62, 0xa5, 0x28, 0x84,
    /* U+0057 "W" */
    0x8c, 0x63, 0x1a, 0xd7, 0x71,
    /* U+0058 "X" */
    0x8c, 0x54, 0x42, 0x2a, 0x31,
    /* U+0059 "Y" */
    0x8c, 0x54, 0xa2, 0x10, 0x84,
    /* U+005A "Z" */
    0xf8, 0x44, 0x44, 0x42, 0x1f,
    /* U+005B "[" */
    0xf2, 0x49, 0x27,
    /* U+005C "\\" */
    0x88, 0x44, 0x22, 0x11,
    /* U+005D "]" */
    0xe4, 0x92, 0x4f,
    /* U+005E "^" */
    0x22, 0xa2,
    /* U+005F "_" */
    0xf8,
    /* U+0060 "`" */
    0x90,
    /* U+0061 "a" */
    0x70, 0x5f, 0x18, 0xbc,
    /* U+0062 "b" */
    0x84, 0x3d, 0x18, 0xc6, 0x3e,
    /* U+0063 "c" */
    0x74, 0x61, 0x8, 0xb8,
    /* U+0064 "d" */
    0x8, 0x5f, 0x18, 0xc6, 0x2f,
    /* U+0065 "e" */
    0x74, 0x7f, 0x8, 0x3c,
    /* U+0066 "f" */
    0x34, 0xe4, 0x44, 0x44,
    /* U+0067 "g" */
    0x7c, 0x63, 0x18, 0xbc, 0x2e,
    /* U+0068 "h" */
    0x84, 0x3d, 0x18, 0xc6, 0x31,
    /* U+0069 "i" */
    0x48, 0x64, 0x92, 0xe0,
    /* U+006A "j" */
    0x11, 0x3, 0x11, 0x11, 0x19, 0x60,
    /* U+006B "k" */
    0x88, 0x9a, 0xcc, 0xa9,
    /* U+006C "l" */
    0xc9, 0x24, 0x97,
    /* U+006D "m" */
    0xf5, 0x6b, 0x5a, 0xd4,
    /* U+006E "n" */
    0xf4, 0x63, 0x18, 0xc4,
    /* U+006F "o" */
    0x74, 0x63, 0x18, 0xb8,
    /* U+0070 "p" */
    0xf4, 0x63, 0x18, 0xfa, 0x10,
    /* U+0071 "q" */
    0x7c, 0x63, 0x18, 0xbc, 0x21,
    /* U+0072 "r" */
    0xbe, 0x21, 0x8, 0x40,
    /* U+0073 "s" */
    0x7c, 0x1c, 0x10, 0xf8,
    /* U+0074 "t" */
    0x44, 0xe4, 0x44, 0x43,
    /* U+0075 "u" */
    0x8c, 0x63, 0x18, 0xbc,
    /* U+0076 "v" */
    0x8c, 0x54, 0xa2, 0x10,
    /* U+0077 "w" */
    0x8c, 0x6b, 0x5a, 0xb8,
    /* U+0078 "x" */
    0x8a, 0x88, 0x45, 0x44,
    /* U+0079 "y" */
    0x8c, 0x63, 0x18, 0xbc, 0x2e,
    /* U+007A "z" */
    0xf8, 0x88, 0x88, 0x7c,
    /* U+007B "{" */
    0x34, 0x48, 0x44, 0x43,
    /* U+007C "|" */
    0xff,
    /* U+007D "}" */
    0xc2, 0x21, 0x22, 0x2c,
    /* U+007E "~" */
    0x4d, 0x64,
    /* U+00A0 " " */
    /* U+00A1 "¡" */
    0xdf,
    /* U+00A2 "¢" */
    0x23, 0xab, 0x4a, 0x55, 0xc4,
    /* U+00A3 "£" */
    0x32, 0x51, 0xe4, 0x21, 0x3f,
    /* U+00A4 "¤" */
    0x96, 0x99, 0x69,
    /* U+00A5 "¥" */
    0x8c, 0x54, 0x47, 0x11, 0xc4,
    /* U+00A6 "¦" */
    0xe7,
    /* U+00A7 "§" */
    0x69, 0x4a, 0x95, 0x29, 0x60,
    /* U+00A8 "¨" */
    0xb4,
    /* U+00A9 "©" */
    0x7a, 0x1b, 0x69, 0xa6, 0xd8, 0x5e,
    /* U+00AA "ª" */
    0x61, 0x79, 0x70, 0xf0,
    /* U+00AB "«" */
    0x14, 0xa5, 0x28, 0x50, 0xa1, 0x40,
    /* U+00AC "¬" */
    0xf8, 0x42, 0x10,
    /* U+00AD "­" */
    0xf0,
    /* U+00AE "®" */
    0x7a, 0x1b, 0x6b, 0xb6, 0xb8, 0x5e,
    /* U+00AF "¯" */
    0xe0,
    /* U+00B0 "°" */
    0x55, 0x0,
    /* U+00B1 "±" */
    0x21, 0x3e, 0x42, 0x3, 0xe0,
    /* U+00B2 "²" */
    0x69, 0x24, 0xf0,
    /* U+00B3 "³" */
    0xe1, 0x61, 0xe0,
    /* U+00B4 "´" */
    0x60,
    /* U+00B5 "µ" */
    0x8c, 0x63, 0x19, 0xf6, 0x10,
    /* U+00B6 "¶" */
    0x7d, 0x6b, 0x56, 0x94, 0xa5,
    /* U+00B7 "·" */
    0xc0,
    /* U+00B8 "¸" */
    0x58,
    /* U+00B9 "¹" */
    0x59, 0x2e,
    /* U+00BA "º" */
    0x69, 0x99, 0x60, 0xf0,
    /* U+00BB "»" */
    0xa1, 0x42, 0x85, 0x29, 0x4a, 0x0,
    /* U+00BC "¼" */
    0x43, 0x4, 0x52, 0x50, 0x84, 0xa6, 0x29, 0xe0,
    0x82,
    /* U+00BD "½" */
    0x43, 0x4, 0x52, 0x50, 0x84, 0x26, 0x24, 0x21,
    0xf,
    /* U+00BE "¾" */
    0xe0, 0x46, 0x5, 0xe8, 0x42, 0x53, 0x94, 0xf0,
    0x41,
    /* U+00BF "¿" */
    0x21, 0x0, 0x44, 0x46, 0x2e,
    /* U+00C0 "À" */
    0x41, 0x1d, 0x18, 0xc7, 0xf1, 0x8c, 0x40,
    /* U+00C1 "Á" */
    0x11, 0x1d, 0x18, 0xc7, 0xf1, 0x8c, 0x40,
    /* U+00C2 "Â" */
    0x22, 0x9d, 0x18, 0xc7, 0xf1, 0x8c, 0x40,
    /* U+00C3 "Ã" */
    0x2a, 0x9d, 0x18, 0xc7, 0xf1, 0x8c, 0x40,
    /* U+00C4 "Ä" */
    0x52, 0x9d, 0x18, 0xc7, 0xf1, 0x8c, 0x40,
    /* U+00C5 "Å" */
    0x22, 0x9d, 0x18, 0xc7, 0xf1, 0x8c, 0x40,
    /* U+00C6 "Æ" */
    0x7e, 0x49, 0x3f, 0x92, 0x49, 0x27,
    /* U+00C7 "Ç" */
    0x74, 0x61, 0x8, 0x42, 0x2e, 0x22, 0x0,
    /* U+00C8 "È" */
    0x41, 0x3f, 0x8, 0x7a, 0x10, 0x87, 0xc0,
    /* U+00C9 "É" */
    0x11, 0x3f, 0x8, 0x7a, 0x10, 0x87, 0xc0,
    /* U+00CA "Ê" */
    0x22, 0xbf, 0x8, 0x7a, 0x10, 0x87, 0xc0,
    /* U+00CB "Ë" */
    0x52, 0xbf, 0x8, 0x7a, 0x10, 0x87, 0xc0,
    /* U+00CC "Ì" */
    0x8b, 0xa4, 0x92, 0x5c,
    /* U+00CD "Í" */
    0x2b, 0xa4, 0x92, 0x5c,
    /* U+00CE "Î" */
    0x57, 0xa4, 0x92, 0x5c,
    /* U+00CF "Ï" */
    0xb7, 0xa4, 0x92, 0x5c,
    /* U+00D0 "Ð" */
    0xe4, 0xa3, 0xd8, 0xc6, 0x5c,
    /* U+00D1 "Ñ" */
    0x2a, 0xa3, 0x1c, 0xd6, 0x71, 0x8c, 0x40,
    /* U+00D2 "Ò" */
    0x41, 0x1d, 0x18, 0xc6, 0x31, 0x8b, 0x80,
    /* U+00D3 "Ó" */
    0x11, 0x1d, 0x18, 0xc6, 0x31, 0x8b, 0x80,
    /* U+00D4 "Ô" */
    0x22, 0x9d, 0x18, 0xc6, 0x31, 0x8b, 0x80,
    /* U+00D5 "Õ" */
    0x2a, 0x9d, 0x18, 0xc6, 0x31, 0x8b, 0x80,
    /* U+00D6 "Ö" */
    0x52, 0x9d, 0x18, 0xc6, 0x31, 0x8b, 0x80,
    /* U+00D7 "×" */
    0x8a, 0x88, 0xa8, 0x80,
    /* U+00D8 "Ø" */
    0x76, 0x29, 0xaa, 0xca, 0x28, 0x9c,
    /* U+00D9 "Ù" */
    0x41, 0x23, 0x18, 0xc6, 0x31, 0x8b, 0x80,
    /* U+00DA "Ú" */
    0x11, 0x23, 0x18, 0xc6, 0x31, 0x8b, 0x80,
    /* U+00DB "Û" */
    0x22, 0xa3, 0x18, 0xc6, 0x31, 0x8b, 0x80,
    /* U+00DC "Ü" */
    0x52, 0xa3, 0x18, 0xc6, 0x31, 0x8b, 0x80,
    /* U+00DD "Ý" */
    0x11, 0x23, 0x15, 0x28, 0x84, 0x21, 0x0,
    /* U+00DE "Þ" */
    0x87, 0xa3, 0x18, 0xfa, 0x10,
    /* U+00DF "ß" */
    0xe4, 0xa5, 0xe8, 0xc7, 0x36,
    /* U+00E0 "à" */
    0x41, 0x1c, 0x17, 0xc6, 0x2f,
    /* U+00E1 "á" */
    0x11, 0x1c, 0x17, 0xc6, 0x2f,
    /* U+00E2 "â" */
    0x22, 0x9c, 0x17, 0xc6, 0x2f,
    /* U+00E3 "ã" */
    0x2a, 0x9c, 0x17, 0xc6, 0x2f,
    /* U+00E4 "ä" */
    0x52, 0x9c, 0x17, 0xc6, 0x2f,
    /* U+00E5 "å" */
    0x22, 0x9c, 0x17, 0xc6, 0x2f,
    /* U+00E6 "æ" */
    0x71, 0x5b, 0x6a, 0x3c,
    /* U+00E7 "ç" */
    0x74, 0x61, 0x8, 0xb8, 0x88,
    /* U+00E8 "è" */
    0x41, 0x1d, 0x1f, 0xc2, 0xf,
    /* U+00E9 "é" */
    0x11, 0x1d, 0x1f, 0xc2, 0xf,
    /* U+00EA "ê" */
    0x22, 0x9d, 0x1f, 0xc2, 0xf,
    /* U+00EB "ë" */
    0x52, 0x9d, 0x1f, 0xc2, 0xf,
    /* U+00EC "ì" */
    0x8b, 0x24, 0x97,
    /* U+00ED "í" */
    0x2b, 0x24, 0x97,
    /* U+00EE "î" */
    0x57, 0x24, 0x97,
    /* U+00EF "ï" */
    0xb7, 0x24, 0x97,
    /* U+00F0 "ð" */
    0xa2, 0x28, 0xe8, 0xc6, 0x31, 0x70,
    /* U+00F1 "ñ" */
    0x2a, 0xbd, 0x18, 0xc6, 0x31,
    /* U+00F2 "ò" */
    0x41, 0x1d, 0x18, 0xc6, 0x2e,
    /* U+00F3 "ó" */
    0x11, 0x1d, 0x18, 0xc6, 0x2e,
    /* U+00F4 "ô" */
    0x22, 0x9d, 0x18, 0xc6, 0x2e,
    /* U+00F5 "õ" */
    0x2a, 0x9d, 0x18, 0xc6, 0x2e,
    /* U+00F6 "ö" */
    0x52, 0x9d, 0x18, 0xc6, 0x2e,
    /* U+00F7 "÷" */
    0x21, 0x1, 0xf0, 0x10, 0x80,
    /* U+00F8 "ø" */
    0x76, 0x6a, 0xb2, 0x89, 0xc0,
    /* U+00F9 "ù" */
    0x41, 0x23, 0x18, 0xc6, 0x2f,
    /* U+00FA "ú" */
    0x11, 0x23, 0x18, 0xc6, 0x2f,
    /* U+00FB "û" */
    0x22, 0xa3, 0x18, 0xc6, 0x2f,
    /* U+00FC "ü" */
    0x52, 0xa3, 0x18, 0xc6, 0x2f,
    /* U+00FD "ý" */
    0x11, 0x23, 0x18, 0xc6, 0x2f, 0xb, 0x80,
    /* U+00FE "þ" */
    0x84, 0x3d, 0x18, 0xc6, 0x3e, 0x84, 0x0,
    /* U+00FF "ÿ" */
    0x52, 0xa3, 0x18, 0xc6, 0x2f, 0xb, 0x80,
    /* U+1E9E "ẞ" */
    0xfc, 0x65, 0x68, 0xc7, 0x36,
    /* U+2013 "–" */
    0xf8,
    /* U+2014 "—" */
    0xf8,
    /* U+2018 "‘" */
    0x68,
    /* U+2019 "’" */
    0x58,
    /* U+201A "‚" */
    0x58,
    /* U+201B "‛" */
    0xa4,
    /* U+201C "“" */
    0x5a, 0xa0,
    /* U+201D "”" */
    0x55, 0xa0,
    /* U+201E "„" */
    0x55, 0xa0,
    /* U+2022 "•" */
    0x6f, 0xf6,
    /* U+2026 "…" */
    0xad, 0x40,
    /* U+20AC "€" */
    0x39, 0x1f, 0x10, 0xf1, 0x13, 0x80,
};

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 96, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 0, .adv_w = 96, .box_w = 1, .box_h = 8, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 1, .adv_w = 96, .box_w = 3, .box_h = 3, .ofs_x = 1, .ofs_y = 6},
    {.bitmap_index = 3, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 8, .adv_w = 96, .box_w = 5, .box_h = 9, .ofs_x = 0, .ofs_y = -1},
    {.bitmap_index = 14, .adv_w = 96, .box_w = 6, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 20, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 25, .adv_w = 96, .box_w = 1, .box_h = 3, .ofs_x = 2, .ofs_y = 6},
    {.bitmap_index = 26, .adv_w = 96, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 29, .adv_w = 96, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 32, .adv_w = 96, .box_w = 5, .box_h = 5, .ofs_x = 0, .ofs_y = 1},
    {.bitmap_index = 36, .adv_w = 96, .box_w = 5, .box_h = 5, .ofs_x = 0, .ofs_y = 1},
    {.bitmap_index = 40, .adv_w = 96, .box_w = 2, .box_h = 3, .ofs_x = 1, .ofs_y = -1},
    {.bitmap_index = 41, .adv_w = 96, .box_w = 5, .box_h = 1, .ofs_x = 0, .ofs_y = 3},
    {.bitmap_index = 42, .adv_w = 96, .box_w = 1, .box_h = 2, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 43, .adv_w = 96, .box_w = 4, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 47, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 52, .adv_w = 96, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 55, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 60, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 65, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 70, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 75, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 80, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 85, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 90, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 95, .adv_w = 96, .box_w = 1, .box_h = 6, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 96, .adv_w = 96, .box_w = 2, .box_h = 7, .ofs_x = 1, .ofs_y = -1},
    {.bitmap_index = 98, .adv_w = 96, .box_w = 4, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 102, .adv_w = 96, .box_w = 5, .box_h = 4, .ofs_x = 0, .ofs_y = 2},
    {.bitmap_index = 105, .adv_w = 96, .box_w = 4, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 109, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 114, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 119, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 124, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 129, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 134, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 139, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 144, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 149, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 154, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 159, .adv_w = 96, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 162, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 167, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 172, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 177, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 182, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 187, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 192, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 197, .adv_w = 96, .box_w = 5, .box_h = 9, .ofs_x = 0, .ofs_y = -1},
    {.bitmap_index = 203, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 208, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 213, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 218, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 223, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 228, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 233, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 238, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 243, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 248, .adv_w = 96, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 251, .adv_w = 96, .box_w = 4, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 255, .adv_w = 96, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 258, .adv_w = 96, .box_w = 5, .box_h = 3, .ofs_x = 0, .ofs_y = 6},
    {.bitmap_index = 260, .adv_w = 96, .box_w = 5, .box_h = 1, .ofs_x = 0, .ofs_y = -1},
    {.bitmap_index = 261, .adv_w = 96, .box_w = 2, .box_h = 2, .ofs_x = 1, .ofs_y = 8},
    {.bitmap_index = 262, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 266, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 271, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 275, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 280, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 284, .adv_w = 96, .box_w = 4, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 288, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 293, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 298, .adv_w = 96, .box_w = 3, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 302, .adv_w = 96, .box_w = 4, .box_h = 11, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 308, .adv_w = 96, .box_w = 4, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 312, .adv_w = 96, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 315, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 319, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 323, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 327, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 332, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 337, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 341, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 345, .adv_w = 96, .box_w = 4, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 349, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 353, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 357, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 361, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 365, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 370, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 374, .adv_w = 96, .box_w = 4, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 378, .adv_w = 96, .box_w = 1, .box_h = 8, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 379, .adv_w = 96, .box_w = 4, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 383, .adv_w = 96, .box_w = 5, .box_h = 3, .ofs_x = 0, .ofs_y = 6},
    {.bitmap_index = 385, .adv_w = 96, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 385, .adv_w = 96, .box_w = 1, .box_h = 8, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 386, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = -1},
    {.bitmap_index = 391, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 396, .adv_w = 96, .box_w = 4, .box_h = 6, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 399, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 404, .adv_w = 96, .box_w = 1, .box_h = 8, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 405, .adv_w = 96, .box_w = 4, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 410, .adv_w = 96, .box_w = 3, .box_h = 2, .ofs_x = 1, .ofs_y = 8},
    {.bitmap_index = 411, .adv_w = 96, .box_w = 6, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 417, .adv_w = 96, .box_w = 4, .box_h = 7, .ofs_x = 1, .ofs_y = 3},
    {.bitmap_index = 421, .adv_w = 96, .box_w = 6, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 427, .adv_w = 96, .box_w = 5, .box_h = 4, .ofs_x = 0, .ofs_y = 2},
    {.bitmap_index = 430, .adv_w = 96, .box_w = 4, .box_h = 1, .ofs_x = 1, .ofs_y = 3},
    {.bitmap_index = 431, .adv_w = 96, .box_w = 6, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 437, .adv_w = 96, .box_w = 3, .box_h = 1, .ofs_x = 1, .ofs_y = 9},
    {.bitmap_index = 438, .adv_w = 96, .box_w = 3, .box_h = 3, .ofs_x = 1, .ofs_y = 6},
    {.bitmap_index = 440, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 445, .adv_w = 96, .box_w = 4, .box_h = 5, .ofs_x = 1, .ofs_y = 4},
    {.bitmap_index = 448, .adv_w = 96, .box_w = 4, .box_h = 5, .ofs_x = 1, .ofs_y = 4},
    {.bitmap_index = 451, .adv_w = 96, .box_w = 2, .box_h = 2, .ofs_x = 2, .ofs_y = 8},
    {.bitmap_index = 452, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 457, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 462, .adv_w = 96, .box_w = 1, .box_h = 2, .ofs_x = 2, .ofs_y = 3},
    {.bitmap_index = 463, .adv_w = 96, .box_w = 2, .box_h = 3, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 464, .adv_w = 96, .box_w = 3, .box_h = 5, .ofs_x = 2, .ofs_y = 4},
    {.bitmap_index = 466, .adv_w = 96, .box_w = 4, .box_h = 7, .ofs_x = 1, .ofs_y = 3},
    {.bitmap_index = 470, .adv_w = 96, .box_w = 6, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 476, .adv_w = 96, .box_w = 6, .box_h = 12, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 485, .adv_w = 96, .box_w = 6, .box_h = 12, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 494, .adv_w = 96, .box_w = 6, .box_h = 12, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 503, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 508, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 515, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 522, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 529, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 536, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 543, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 550, .adv_w = 96, .box_w = 6, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 556, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 563, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 570, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 577, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 584, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 591, .adv_w = 96, .box_w = 3, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 595, .adv_w = 96, .box_w = 3, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 599, .adv_w = 96, .box_w = 3, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 603, .adv_w = 96, .box_w = 3, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 607, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 612, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 619, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 626, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 633, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 640, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 647, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 654, .adv_w = 96, .box_w = 5, .box_h = 5, .ofs_x = 0, .ofs_y = 1},
    {.bitmap_index = 658, .adv_w = 96, .box_w = 6, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 664, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 671, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 678, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 685, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 692, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 699, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 704, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 709, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 714, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 719, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 724, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 729, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 734, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 739, .adv_w = 96, .box_w = 5, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 743, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 748, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 753, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 758, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 763, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 768, .adv_w = 96, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 771, .adv_w = 96, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 774, .adv_w = 96, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 777, .adv_w = 96, .box_w = 3, .box_h = 8, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 780, .adv_w = 96, .box_w = 5, .box_h = 9, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 786, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 791, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 796, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 801, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 806, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 811, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 816, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 821, .adv_w = 96, .box_w = 6, .box_h = 6, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 826, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 831, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 836, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 841, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 846, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 853, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 860, .adv_w = 96, .box_w = 5, .box_h = 10, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 867, .adv_w = 96, .box_w = 5, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 872, .adv_w = 96, .box_w = 5, .box_h = 1, .ofs_x = 0, .ofs_y = 3},
    {.bitmap_index = 873, .adv_w = 96, .box_w = 5, .box_h = 1, .ofs_x = 0, .ofs_y = 3},
    {.bitmap_index = 874, .adv_w = 96, .box_w = 2, .box_h = 3, .ofs_x = 2, .ofs_y = 6},
    {.bitmap_index = 875, .adv_w = 96, .box_w = 2, .box_h = 3, .ofs_x = 1, .ofs_y = 6},
    {.bitmap_index = 876, .adv_w = 96, .box_w = 2, .box_h = 3, .ofs_x = 1, .ofs_y = -1},
    {.bitmap_index = 877, .adv_w = 96, .box_w = 2, .box_h = 3, .ofs_x = 2, .ofs_y = 6},
    {.bitmap_index = 878, .adv_w = 96, .box_w = 4, .box_h = 3, .ofs_x = 1, .ofs_y = 6},
    {.bitmap_index = 880, .adv_w = 96, .box_w = 4, .box_h = 3, .ofs_x = 1, .ofs_y = 6},
    {.bitmap_index = 882, .adv_w = 96, .box_w = 4, .box_h = 3, .ofs_x = 0, .ofs_y = -1},
    {.bitmap_index = 884, .adv_w = 96, .box_w = 4, .box_h = 4, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 886, .adv_w = 96, .box_w = 5, .box_h = 2, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 888, .adv_w = 96, .box_w = 6, .box_h = 7, .ofs_x = 0, .ofs_y = 0}
};

static const uint16_t unicode_list_0[] = {
    0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7, 0x8, 0x9, 0xa, 0xb, 0xc, 0xd, 0xe, 0xf, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x2b, 0x2c, 0x2d, 0x2e, 0x2f, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f, 0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x5b, 0x5c, 0x5d, 0x5e, 0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x8b, 0x8c, 0x8d, 0x8e, 0x8f, 0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0x9b, 0x9c, 0x9d, 0x9e, 0x9f, 0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf, 0xc0, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xcb, 0xcc, 0xcd, 0xce, 0xcf, 0xd0, 0xd1, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xdb, 0xdc, 0xdd, 0xde, 0xdf, 0x1e7e, 0x1ff3, 0x1ff4, 0x1ff8, 0x1ff9, 0x1ffa, 0x1ffb, 0x1ffc, 0x1ffd, 0x1ffe, 0x2002, 0x2006, 0x208c
};

static const lv_font_fmt_txt_cmap_t cmaps[] = {
    {
        .range_start = 32, .range_length = 8333, .glyph_id_start = 1,
        .unicode_list = unicode_list_0, .glyph_id_ofs_list = NULL, .list_length = 204,
        .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY
    }
};

static const lv_font_fmt_txt_dsc_t font_dsc = {
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 1,
    .bpp = 1,
    .kern_classes = 0,
    .bitmap_format = 0,
};

const lv_font_t mono_d_caption_12 = {
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = 12,
    .base_line = 2,
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = -1,
    .underline_thickness = 1,
    .dsc = &font_dsc,
    .fallback = NULL,
    .user_data = NULL,
};
