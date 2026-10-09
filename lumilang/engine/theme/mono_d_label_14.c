/*******************************************************************************
 * Size: 14 px
 * Bpp: 1
 * Opts: tools/monofonts.py terminus:terminus-font-4.49.1/ter-u14n.bdf -r 0x20-0x7E,0xA0-0xFF,0x2013-0x2014,0x2018-0x201D,0x2022,0x2026,0x20AC,0x201E,0x1E9E --format lvgl (bdf, 1 bpp, unscaled)
 * Font: Terminus-DF, modified from Terminus Font 4.49.1 (adds U+1E9E), Copyright (C) 2020 Dimitar Toshkov Zhekov, SIL Open Font License 1.1; not the Reserved Font Name "Terminus Font"
 ******************************************************************************/

#include "lvgl.h"

static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+0020 " " */
    /* U+0021 "!" */
    0xfe, 0xc0,
    /* U+0022 "\"" */
    0x99, 0x90,
    /* U+0023 "#" */
    0x49, 0x24, 0xbf, 0x49, 0x2f, 0xd2, 0x49, 0x20,
    /* U+0024 "$" */
    0x10, 0x21, 0xf4, 0x99, 0x12, 0x1f, 0x9, 0x13,
    0x25, 0xf0, 0x81, 0x0,
    /* U+0025 "%" */
    0x65, 0x29, 0xa0, 0x41, 0x2, 0x8, 0x16, 0x52,
    0x98,
    /* U+0026 "&" */
    0x31, 0x24, 0x8c, 0x62, 0x58, 0xa2, 0x89, 0xd0,
    /* U+0027 "'" */
    0xe0,
    /* U+0028 "(" */
    0x2a, 0x49, 0x24, 0x44,
    /* U+0029 ")" */
    0x88, 0x92, 0x49, 0x50,
    /* U+002A "*" */
    0x48, 0xcf, 0xcc, 0x48,
    /* U+002B "+" */
    0x21, 0x3e, 0x42, 0x0,
    /* U+002C "," */
    0x58,
    /* U+002D "-" */
    0xfc,
    /* U+002E "." */
    0xc0,
    /* U+002F "/" */
    0x8, 0x44, 0x22, 0x11, 0x8, 0x84, 0x0,
    /* U+0030 "0" */
    0x7a, 0x18, 0x63, 0x96, 0x9c, 0x61, 0x85, 0xe0,
    /* U+0031 "1" */
    0x23, 0x28, 0x42, 0x10, 0x84, 0x27, 0xc0,
    /* U+0032 "2" */
    0x7a, 0x18, 0x41, 0x8, 0x42, 0x10, 0x83, 0xf0,
    /* U+0033 "3" */
    0x7a, 0x18, 0x41, 0x38, 0x10, 0x61, 0x85, 0xe0,
    /* U+0034 "4" */
    0x4, 0x31, 0x49, 0x46, 0x1f, 0xc1, 0x4, 0x10,
    /* U+0035 "5" */
    0xfe, 0x8, 0x20, 0xf8, 0x10, 0x41, 0x85, 0xe0,
    /* U+0036 "6" */
    0x39, 0x8, 0x20, 0xfa, 0x18, 0x61, 0x85, 0xe0,
    /* U+0037 "7" */
    0xfc, 0x10, 0x42, 0x8, 0x41, 0x8, 0x20, 0x80,
    /* U+0038 "8" */
    0x7a, 0x18, 0x61, 0x7a, 0x18, 0x61, 0x85, 0xe0,
    /* U+0039 "9" */
    0x7a, 0x18, 0x61, 0x85, 0xf0, 0x41, 0x9, 0xc0,
    /* U+003A ":" */
    0xc6,
    /* U+003B ";" */
    0x50, 0x16,
    /* U+003C "<" */
    0x8, 0x88, 0x88, 0x20, 0x82, 0x8,
    /* U+003D "=" */
    0xfc, 0x0, 0x3f,
    /* U+003E ">" */
    0x82, 0x8, 0x20, 0x88, 0x88, 0x80,
    /* U+003F "?" */
    0x7a, 0x18, 0x61, 0x8, 0x41, 0x0, 0x10, 0x40,
    /* U+0040 "@" */
    0x7d, 0x6, 0x7d, 0x1a, 0x34, 0x69, 0xcd, 0x80,
    0xfc,
    /* U+0041 "A" */
    0x7a, 0x18, 0x61, 0x87, 0xf8, 0x61, 0x86, 0x10,
    /* U+0042 "B" */
    0xfa, 0x18, 0x61, 0xfa, 0x18, 0x61, 0x87, 0xe0,
    /* U+0043 "C" */
    0x7a, 0x18, 0x60, 0x82, 0x8, 0x21, 0x85, 0xe0,
    /* U+0044 "D" */
    0xf2, 0x28, 0x61, 0x86, 0x18, 0x61, 0x8b, 0xc0,
    /* U+0045 "E" */
    0xfe, 0x8, 0x20, 0xf2, 0x8, 0x20, 0x83, 0xf0,
    /* U+0046 "F" */
    0xfe, 0x8, 0x20, 0xf2, 0x8, 0x20, 0x82, 0x0,
    /* U+0047 "G" */
    0x7a, 0x18, 0x60, 0x82, 0x78, 0x61, 0x85, 0xe0,
    /* U+0048 "H" */
    0x86, 0x18, 0x61, 0xfe, 0x18, 0x61, 0x86, 0x10,
    /* U+0049 "I" */
    0xe9, 0x24, 0x92, 0x5c,
    /* U+004A "J" */
    0x1c, 0x20, 0x82, 0x8, 0x20, 0xa2, 0x89, 0xc0,
    /* U+004B "K" */
    0x86, 0x29, 0x28, 0xc3, 0xa, 0x24, 0x8a, 0x10,
    /* U+004C "L" */
    0x82, 0x8, 0x20, 0x82, 0x8, 0x20, 0x83, 0xf0,
    /* U+004D "M" */
    0x83, 0x8e, 0xac, 0x99, 0x30, 0x60, 0xc1, 0x83,
    0x4,
    /* U+004E "N" */
    0x86, 0x18, 0x71, 0xa6, 0x58, 0xe1, 0x86, 0x10,
    /* U+004F "O" */
    0x7a, 0x18, 0x61, 0x86, 0x18, 0x61, 0x85, 0xe0,
    /* U+0050 "P" */
    0xfa, 0x18, 0x61, 0x87, 0xe8, 0x20, 0x82, 0x0,
    /* U+0051 "Q" */
    0x7a, 0x18, 0x61, 0x86, 0x18, 0x61, 0x95, 0xe0,
    0x40,
    /* U+0052 "R" */
    0xfa, 0x18, 0x61, 0x87, 0xea, 0x24, 0x8a, 0x10,
    /* U+0053 "S" */
    0x7a, 0x18, 0x20, 0x78, 0x10, 0x61, 0x85, 0xe0,
    /* U+0054 "T" */
    0xfe, 0x20, 0x40, 0x81, 0x2, 0x4, 0x8, 0x10,
    0x20,
    /* U+0055 "U" */
    0x86, 0x18, 0x61, 0x86, 0x18, 0x61, 0x85, 0xe0,
    /* U+0056 "V" */
    0x86, 0x18, 0x61, 0x85, 0x24, 0x92, 0x30, 0xc0,
    /* U+0057 "W" */
    0x83, 0x6, 0xc, 0x18, 0x32, 0x64, 0xd5, 0xc7,
    0x4,
    /* U+0058 "X" */
    0x86, 0x14, 0x92, 0x30, 0xc4, 0x92, 0x86, 0x10,
    /* U+0059 "Y" */
    0x83, 0x5, 0x12, 0x22, 0x82, 0x4, 0x8, 0x10,
    0x20,
    /* U+005A "Z" */
    0xfc, 0x10, 0x42, 0x10, 0x84, 0x20, 0x83, 0xf0,
    /* U+005B "[" */
    0xf2, 0x49, 0x24, 0x9c,
    /* U+005C "\\" */
    0x84, 0x10, 0x82, 0x10, 0x42, 0x8, 0x40,
    /* U+005D "]" */
    0xe4, 0x92, 0x49, 0x3c,
    /* U+005E "^" */
    0x22, 0xa2,
    /* U+005F "_" */
    0xfc,
    /* U+0060 "`" */
    0x90,
    /* U+0061 "a" */
    0x78, 0x17, 0xe1, 0x86, 0x17, 0xc0,
    /* U+0062 "b" */
    0x82, 0x8, 0x3e, 0x86, 0x18, 0x61, 0x87, 0xe0,
    /* U+0063 "c" */
    0x7a, 0x18, 0x20, 0x82, 0x17, 0x80,
    /* U+0064 "d" */
    0x4, 0x10, 0x5f, 0x86, 0x18, 0x61, 0x85, 0xf0,
    /* U+0065 "e" */
    0x7a, 0x18, 0x7f, 0x82, 0x7, 0x80,
    /* U+0066 "f" */
    0x1c, 0x82, 0x3e, 0x20, 0x82, 0x8, 0x20, 0x80,
    /* U+0067 "g" */
    0x7e, 0x18, 0x61, 0x86, 0x17, 0xc1, 0x78,
    /* U+0068 "h" */
    0x82, 0x8, 0x3e, 0x86, 0x18, 0x61, 0x86, 0x10,
    /* U+0069 "i" */
    0x48, 0x64, 0x92, 0x5c,
    /* U+006A "j" */
    0x8, 0x40, 0x30, 0x84, 0x21, 0xc, 0x62, 0xe0,
    /* U+006B "k" */
    0x82, 0x8, 0x21, 0x8a, 0x4e, 0x24, 0x8a, 0x10,
    /* U+006C "l" */
    0xc9, 0x24, 0x92, 0x5c,
    /* U+006D "m" */
    0xfd, 0x26, 0x4c, 0x99, 0x32, 0x64, 0x80,
    /* U+006E "n" */
    0xfa, 0x18, 0x61, 0x86, 0x18, 0x40,
    /* U+006F "o" */
    0x7a, 0x18, 0x61, 0x86, 0x17, 0x80,
    /* U+0070 "p" */
    0xfa, 0x18, 0x61, 0x86, 0x1f, 0xa0, 0x80,
    /* U+0071 "q" */
    0x7e, 0x18, 0x61, 0x86, 0x17, 0xc1, 0x4,
    /* U+0072 "r" */
    0xbf, 0x8, 0x20, 0x82, 0x8, 0x0,
    /* U+0073 "s" */
    0x7e, 0x8, 0x1e, 0x4, 0x1f, 0x80,
    /* U+0074 "t" */
    0x20, 0x82, 0x3e, 0x20, 0x82, 0x8, 0x20, 0x70,
    /* U+0075 "u" */
    0x86, 0x18, 0x61, 0x86, 0x17, 0xc0,
    /* U+0076 "v" */
    0x86, 0x18, 0x52, 0x48, 0xc3, 0x0,
    /* U+0077 "w" */
    0x83, 0x6, 0x4c, 0x99, 0x32, 0x5f, 0x0,
    /* U+0078 "x" */
    0x86, 0x14, 0x8c, 0x4a, 0x18, 0x40,
    /* U+0079 "y" */
    0x86, 0x18, 0x61, 0x86, 0x17, 0xc1, 0x78,
    /* U+007A "z" */
    0xfc, 0x21, 0x8, 0x42, 0xf, 0xc0,
    /* U+007B "{" */
    0x34, 0x44, 0x84, 0x44, 0x43,
    /* U+007C "|" */
    0xff, 0xc0,
    /* U+007D "}" */
    0xc2, 0x22, 0x12, 0x22, 0x2c,
    /* U+007E "~" */
    0x63, 0x26, 0x30,
    /* U+00A0 " " */
    /* U+00A1 "¡" */
    0xdf, 0xc0,
    /* U+00A2 "¢" */
    0x10, 0x21, 0xf4, 0x99, 0x12, 0x24, 0x49, 0x7c,
    0x20, 0x40,
    /* U+00A3 "£" */
    0x31, 0x24, 0x10, 0xf1, 0x4, 0x10, 0x47, 0xf0,
    /* U+00A4 "¤" */
    0x8b, 0xa3, 0x18, 0xba, 0x20,
    /* U+00A5 "¥" */
    0x83, 0x5, 0x11, 0x41, 0xf, 0x84, 0x3e, 0x10,
    0x20,
    /* U+00A6 "¦" */
    0xf3, 0xc0,
    /* U+00A7 "§" */
    0x74, 0x60, 0xc9, 0x46, 0x29, 0x30, 0x62, 0xe0,
    /* U+00A8 "¨" */
    0x99,
    /* U+00A9 "©" */
    0x7e, 0x81, 0x99, 0xa5, 0xa1, 0xa5, 0x99, 0x81,
    0x7e,
    /* U+00AA "ª" */
    0x70, 0x5f, 0x17, 0x83, 0xe0,
    /* U+00AB "«" */
    0x12, 0x49, 0x24, 0x84, 0x84, 0x84, 0x80,
    /* U+00AC "¬" */
    0xfc, 0x10, 0x41,
    /* U+00AD "­" */
    0xf0,
    /* U+00AE "®" */
    0x7e, 0x81, 0xb9, 0xa5, 0xb9, 0xa9, 0xa5, 0x81,
    0x7e,
    /* U+00AF "¯" */
    0xf0,
    /* U+00B0 "°" */
    0x69, 0x96,
    /* U+00B1 "±" */
    0x21, 0x3e, 0x42, 0x3, 0xe0,
    /* U+00B2 "²" */
    0x69, 0x12, 0x4f,
    /* U+00B3 "³" */
    0xe1, 0x61, 0x1e,
    /* U+00B4 "´" */
    0x60,
    /* U+00B5 "µ" */
    0x86, 0x18, 0x61, 0x86, 0x3f, 0x60, 0x80,
    /* U+00B6 "¶" */
    0x7f, 0x26, 0x4c, 0x99, 0x2e, 0x44, 0x89, 0x12,
    0x24,
    /* U+00B7 "·" */
    0xc0,
    /* U+00B8 "¸" */
    0x58,
    /* U+00B9 "¹" */
    0x59, 0x25, 0xc0,
    /* U+00BA "º" */
    0x74, 0x63, 0x17, 0x3, 0xe0,
    /* U+00BB "»" */
    0x90, 0x90, 0x90, 0x92, 0x49, 0x24, 0x0,
    /* U+00BC "¼" */
    0x20, 0xc0, 0x81, 0x12, 0x41, 0x4, 0x11, 0x47,
    0x14, 0x78, 0x10, 0x20,
    /* U+00BD "½" */
    0x20, 0xc0, 0x81, 0x12, 0x41, 0x4, 0x10, 0x4d,
    0x24, 0x10, 0x41, 0xe0,
    /* U+00BE "¾" */
    0xe0, 0x21, 0x80, 0x9e, 0x41, 0x4, 0x11, 0x47,
    0x14, 0x78, 0x10, 0x20,
    /* U+00BF "¿" */
    0x20, 0x80, 0x8, 0x21, 0x8, 0x61, 0x85, 0xe0,
    /* U+00C0 "À" */
    0x20, 0x40, 0x1e, 0x86, 0x18, 0x7f, 0x86, 0x18,
    0x61,
    /* U+00C1 "Á" */
    0x10, 0x80, 0x1e, 0x86, 0x18, 0x7f, 0x86, 0x18,
    0x61,
    /* U+00C2 "Â" */
    0x31, 0x20, 0x1e, 0x86, 0x18, 0x7f, 0x86, 0x18,
    0x61,
    /* U+00C3 "Ã" */
    0x66, 0x60, 0x1e, 0x86, 0x18, 0x7f, 0x86, 0x18,
    0x61,
    /* U+00C4 "Ä" */
    0x49, 0x20, 0x1e, 0x86, 0x18, 0x7f, 0x86, 0x18,
    0x61,
    /* U+00C5 "Å" */
    0x31, 0x23, 0x1e, 0x86, 0x18, 0x7f, 0x86, 0x18,
    0x61,
    /* U+00C6 "Æ" */
    0x7f, 0x22, 0x44, 0x8f, 0xd2, 0x24, 0x48, 0x91,
    0x3c,
    /* U+00C7 "Ç" */
    0x7a, 0x18, 0x60, 0x82, 0x8, 0x21, 0x85, 0xe2,
    0x10,
    /* U+00C8 "È" */
    0x20, 0x40, 0x3f, 0x82, 0x8, 0x3c, 0x82, 0x8,
    0x3f,
    /* U+00C9 "É" */
    0x10, 0x80, 0x3f, 0x82, 0x8, 0x3c, 0x82, 0x8,
    0x3f,
    /* U+00CA "Ê" */
    0x31, 0x20, 0x3f, 0x82, 0x8, 0x3c, 0x82, 0x8,
    0x3f,
    /* U+00CB "Ë" */
    0x49, 0x20, 0x3f, 0x82, 0x8, 0x3c, 0x82, 0x8,
    0x3f,
    /* U+00CC "Ì" */
    0x88, 0x74, 0x92, 0x49, 0x70,
    /* U+00CD "Í" */
    0x28, 0x74, 0x92, 0x49, 0x70,
    /* U+00CE "Î" */
    0x69, 0xe, 0x44, 0x44, 0x44, 0x4e,
    /* U+00CF "Ï" */
    0x8c, 0x40, 0xe2, 0x10, 0x84, 0x21, 0x8, 0xe0,
    /* U+00D0 "Ð" */
    0x78, 0x89, 0xa, 0x1f, 0x28, 0x50, 0xa1, 0x44,
    0xf0,
    /* U+00D1 "Ñ" */
    0x66, 0x60, 0x21, 0x87, 0x1a, 0x65, 0x8e, 0x18,
    0x61,
    /* U+00D2 "Ò" */
    0x20, 0x40, 0x1e, 0x86, 0x18, 0x61, 0x86, 0x18,
    0x5e,
    /* U+00D3 "Ó" */
    0x10, 0x80, 0x1e, 0x86, 0x18, 0x61, 0x86, 0x18,
    0x5e,
    /* U+00D4 "Ô" */
    0x31, 0x20, 0x1e, 0x86, 0x18, 0x61, 0x86, 0x18,
    0x5e,
    /* U+00D5 "Õ" */
    0x66, 0x60, 0x1e, 0x86, 0x18, 0x61, 0x86, 0x18,
    0x5e,
    /* U+00D6 "Ö" */
    0x49, 0x20, 0x1e, 0x86, 0x18, 0x61, 0x86, 0x18,
    0x5e,
    /* U+00D7 "×" */
    0x85, 0x23, 0xc, 0x4a, 0x10,
    /* U+00D8 "Ø" */
    0x3c, 0x43, 0x42, 0x46, 0x4a, 0x52, 0x62, 0x42,
    0xc2, 0x3c,
    /* U+00D9 "Ù" */
    0x20, 0x48, 0x61, 0x86, 0x18, 0x61, 0x86, 0x18,
    0x5e,
    /* U+00DA "Ú" */
    0x10, 0x88, 0x61, 0x86, 0x18, 0x61, 0x86, 0x18,
    0x5e,
    /* U+00DB "Û" */
    0x31, 0x20, 0x21, 0x86, 0x18, 0x61, 0x86, 0x18,
    0x5e,
    /* U+00DC "Ü" */
    0x49, 0x20, 0x21, 0x86, 0x18, 0x61, 0x86, 0x18,
    0x5e,
    /* U+00DD "Ý" */
    0x8, 0x22, 0xc, 0x14, 0x48, 0x8a, 0x8, 0x10,
    0x20, 0x40, 0x80,
    /* U+00DE "Þ" */
    0x82, 0xf, 0xa1, 0x86, 0x18, 0x7e, 0x82, 0x0,
    /* U+00DF "ß" */
    0x72, 0x28, 0xa4, 0xfa, 0x18, 0x61, 0xc6, 0xe0,
    /* U+00E0 "à" */
    0x20, 0x40, 0x1e, 0x5, 0xf8, 0x61, 0x85, 0xf0,
    /* U+00E1 "á" */
    0x10, 0x80, 0x1e, 0x5, 0xf8, 0x61, 0x85, 0xf0,
    /* U+00E2 "â" */
    0x31, 0x20, 0x1e, 0x5, 0xf8, 0x61, 0x85, 0xf0,
    /* U+00E3 "ã" */
    0x66, 0x60, 0x1e, 0x5, 0xf8, 0x61, 0x85, 0xf0,
    /* U+00E4 "ä" */
    0x49, 0x20, 0x1e, 0x5, 0xf8, 0x61, 0x85, 0xf0,
    /* U+00E5 "å" */
    0x31, 0x23, 0x1e, 0x5, 0xf8, 0x61, 0x85, 0xf0,
    /* U+00E6 "æ" */
    0x6c, 0x25, 0xcc, 0xf9, 0x12, 0x1b, 0x0,
    /* U+00E7 "ç" */
    0x7a, 0x18, 0x20, 0x82, 0x17, 0x88, 0x40,
    /* U+00E8 "è" */
    0x20, 0x40, 0x1e, 0x86, 0x1f, 0xe0, 0x81, 0xe0,
    /* U+00E9 "é" */
    0x10, 0x80, 0x1e, 0x86, 0x1f, 0xe0, 0x81, 0xe0,
    /* U+00EA "ê" */
    0x31, 0x20, 0x1e, 0x86, 0x1f, 0xe0, 0x81, 0xe0,
    /* U+00EB "ë" */
    0x49, 0x20, 0x1e, 0x86, 0x1f, 0xe0, 0x81, 0xe0,
    /* U+00EC "ì" */
    0x88, 0x64, 0x92, 0x5c,
    /* U+00ED "í" */
    0x28, 0x64, 0x92, 0x5c,
    /* U+00EE "î" */
    0x69, 0x6, 0x22, 0x22, 0x27,
    /* U+00EF "ï" */
    0x99, 0x6, 0x22, 0x22, 0x27,
    /* U+00F0 "ð" */
    0x50, 0x85, 0x1e, 0x86, 0x18, 0x61, 0x85, 0xe0,
    /* U+00F1 "ñ" */
    0x66, 0x60, 0x3e, 0x86, 0x18, 0x61, 0x86, 0x10,
    /* U+00F2 "ò" */
    0x20, 0x40, 0x1e, 0x86, 0x18, 0x61, 0x85, 0xe0,
    /* U+00F3 "ó" */
    0x10, 0x80, 0x1e, 0x86, 0x18, 0x61, 0x85, 0xe0,
    /* U+00F4 "ô" */
    0x31, 0x20, 0x1e, 0x86, 0x18, 0x61, 0x85, 0xe0,
    /* U+00F5 "õ" */
    0x66, 0x60, 0x1e, 0x86, 0x18, 0x61, 0x85, 0xe0,
    /* U+00F6 "ö" */
    0x49, 0x20, 0x1e, 0x86, 0x18, 0x61, 0x85, 0xe0,
    /* U+00F7 "÷" */
    0x21, 0x1, 0xf0, 0x10, 0x80,
    /* U+00F8 "ø" */
    0x2, 0x79, 0x1a, 0x55, 0x2c, 0x50, 0xde,
    /* U+00F9 "ù" */
    0x20, 0x40, 0x21, 0x86, 0x18, 0x61, 0x85, 0xf0,
    /* U+00FA "ú" */
    0x10, 0x80, 0x21, 0x86, 0x18, 0x61, 0x85, 0xf0,
    /* U+00FB "û" */
    0x31, 0x20, 0x21, 0x86, 0x18, 0x61, 0x85, 0xf0,
    /* U+00FC "ü" */
    0x49, 0x20, 0x21, 0x86, 0x18, 0x61, 0x85, 0xf0,
    /* U+00FD "ý" */
    0x10, 0x80, 0x21, 0x86, 0x18, 0x61, 0x85, 0xf0,
    0x5e,
    /* U+00FE "þ" */
    0x82, 0x8, 0x3e, 0x86, 0x18, 0x61, 0x87, 0xe8,
    0x20,
    /* U+00FF "ÿ" */
    0x49, 0x20, 0x21, 0x86, 0x18, 0x61, 0x85, 0xf0,
    0x5e,
    /* U+1E9E "ẞ" */
    0xfe, 0x18, 0xa4, 0xba, 0x18, 0x61, 0xc6, 0xe0,
    /* U+2013 "–" */
    0xfc,
    /* U+2014 "—" */
    0xfe,
    /* U+2018 "‘" */
    0x68,
    /* U+2019 "’" */
    0x58,
    /* U+201A "‚" */
    0x58,
    /* U+201B "‛" */
    0xa4,
    /* U+201C "“" */
    0x4c, 0xa4,
    /* U+201D "”" */
    0x4a, 0x64,
    /* U+201E "„" */
    0x4a, 0x64,
    /* U+2022 "•" */
    0x6f, 0xf6,
    /* U+2026 "…" */
    0x93, 0x24,
    /* U+20AC "€" */
    0x1c, 0x45, 0x7, 0xc4, 0x1f, 0x10, 0x11, 0x1c,
};

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 128, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 0, .adv_w = 128, .box_w = 1, .box_h = 10, .ofs_x = 3, .ofs_y = 0},
    {.bitmap_index = 2, .adv_w = 128, .box_w = 4, .box_h = 3, .ofs_x = 2, .ofs_y = 8},
    {.bitmap_index = 4, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 12, .adv_w = 128, .box_w = 7, .box_h = 13, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 24, .adv_w = 128, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 33, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 41, .adv_w = 128, .box_w = 1, .box_h = 3, .ofs_x = 3, .ofs_y = 8},
    {.bitmap_index = 42, .adv_w = 128, .box_w = 3, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 46, .adv_w = 128, .box_w = 3, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 50, .adv_w = 128, .box_w = 6, .box_h = 5, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 54, .adv_w = 128, .box_w = 5, .box_h = 5, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 58, .adv_w = 128, .box_w = 2, .box_h = 3, .ofs_x = 2, .ofs_y = -1},
    {.bitmap_index = 59, .adv_w = 128, .box_w = 6, .box_h = 1, .ofs_x = 1, .ofs_y = 4},
    {.bitmap_index = 60, .adv_w = 128, .box_w = 1, .box_h = 2, .ofs_x = 3, .ofs_y = 0},
    {.bitmap_index = 61, .adv_w = 128, .box_w = 5, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 68, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 76, .adv_w = 128, .box_w = 5, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 83, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 91, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 99, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 107, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 115, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 123, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 131, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 139, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 147, .adv_w = 128, .box_w = 1, .box_h = 7, .ofs_x = 3, .ofs_y = 0},
    {.bitmap_index = 148, .adv_w = 128, .box_w = 2, .box_h = 8, .ofs_x = 2, .ofs_y = -1},
    {.bitmap_index = 150, .adv_w = 128, .box_w = 5, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 156, .adv_w = 128, .box_w = 6, .box_h = 4, .ofs_x = 1, .ofs_y = 3},
    {.bitmap_index = 159, .adv_w = 128, .box_w = 5, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 165, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 173, .adv_w = 128, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 182, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 190, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 198, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 206, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 214, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 222, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 230, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 238, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 246, .adv_w = 128, .box_w = 3, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 250, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 258, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 266, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 274, .adv_w = 128, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 283, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 291, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 299, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 307, .adv_w = 128, .box_w = 6, .box_h = 11, .ofs_x = 1, .ofs_y = -1},
    {.bitmap_index = 316, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 324, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 332, .adv_w = 128, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 341, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 349, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 357, .adv_w = 128, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 366, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 374, .adv_w = 128, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 383, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 391, .adv_w = 128, .box_w = 3, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 395, .adv_w = 128, .box_w = 5, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 402, .adv_w = 128, .box_w = 3, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 406, .adv_w = 128, .box_w = 5, .box_h = 3, .ofs_x = 1, .ofs_y = 8},
    {.bitmap_index = 408, .adv_w = 128, .box_w = 6, .box_h = 1, .ofs_x = 1, .ofs_y = -1},
    {.bitmap_index = 409, .adv_w = 128, .box_w = 2, .box_h = 2, .ofs_x = 3, .ofs_y = 10},
    {.bitmap_index = 410, .adv_w = 128, .box_w = 6, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 416, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 424, .adv_w = 128, .box_w = 6, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 430, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 438, .adv_w = 128, .box_w = 6, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 444, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 452, .adv_w = 128, .box_w = 6, .box_h = 9, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 459, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 467, .adv_w = 128, .box_w = 3, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 471, .adv_w = 128, .box_w = 5, .box_h = 12, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 479, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 487, .adv_w = 128, .box_w = 3, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 491, .adv_w = 128, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 498, .adv_w = 128, .box_w = 6, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 504, .adv_w = 128, .box_w = 6, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 510, .adv_w = 128, .box_w = 6, .box_h = 9, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 517, .adv_w = 128, .box_w = 6, .box_h = 9, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 524, .adv_w = 128, .box_w = 6, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 530, .adv_w = 128, .box_w = 6, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 536, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 544, .adv_w = 128, .box_w = 6, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 550, .adv_w = 128, .box_w = 6, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 556, .adv_w = 128, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 563, .adv_w = 128, .box_w = 6, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 569, .adv_w = 128, .box_w = 6, .box_h = 9, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 576, .adv_w = 128, .box_w = 6, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 582, .adv_w = 128, .box_w = 4, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 587, .adv_w = 128, .box_w = 1, .box_h = 10, .ofs_x = 3, .ofs_y = 0},
    {.bitmap_index = 589, .adv_w = 128, .box_w = 4, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 594, .adv_w = 128, .box_w = 7, .box_h = 3, .ofs_x = 0, .ofs_y = 8},
    {.bitmap_index = 597, .adv_w = 128, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 597, .adv_w = 128, .box_w = 1, .box_h = 10, .ofs_x = 3, .ofs_y = 0},
    {.bitmap_index = 599, .adv_w = 128, .box_w = 7, .box_h = 11, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 609, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 617, .adv_w = 128, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 622, .adv_w = 128, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 631, .adv_w = 128, .box_w = 1, .box_h = 10, .ofs_x = 3, .ofs_y = 0},
    {.bitmap_index = 633, .adv_w = 128, .box_w = 5, .box_h = 12, .ofs_x = 1, .ofs_y = -1},
    {.bitmap_index = 641, .adv_w = 128, .box_w = 4, .box_h = 2, .ofs_x = 2, .ofs_y = 10},
    {.bitmap_index = 642, .adv_w = 128, .box_w = 8, .box_h = 9, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 651, .adv_w = 128, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 4},
    {.bitmap_index = 656, .adv_w = 128, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 663, .adv_w = 128, .box_w = 6, .box_h = 4, .ofs_x = 1, .ofs_y = 3},
    {.bitmap_index = 666, .adv_w = 128, .box_w = 4, .box_h = 1, .ofs_x = 2, .ofs_y = 4},
    {.bitmap_index = 667, .adv_w = 128, .box_w = 8, .box_h = 9, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 676, .adv_w = 128, .box_w = 4, .box_h = 1, .ofs_x = 2, .ofs_y = 11},
    {.bitmap_index = 677, .adv_w = 128, .box_w = 4, .box_h = 4, .ofs_x = 2, .ofs_y = 7},
    {.bitmap_index = 679, .adv_w = 128, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 684, .adv_w = 128, .box_w = 4, .box_h = 6, .ofs_x = 2, .ofs_y = 5},
    {.bitmap_index = 687, .adv_w = 128, .box_w = 4, .box_h = 6, .ofs_x = 2, .ofs_y = 5},
    {.bitmap_index = 690, .adv_w = 128, .box_w = 2, .box_h = 2, .ofs_x = 3, .ofs_y = 10},
    {.bitmap_index = 691, .adv_w = 128, .box_w = 6, .box_h = 9, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 698, .adv_w = 128, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 707, .adv_w = 128, .box_w = 1, .box_h = 2, .ofs_x = 3, .ofs_y = 4},
    {.bitmap_index = 708, .adv_w = 128, .box_w = 2, .box_h = 3, .ofs_x = 2, .ofs_y = -2},
    {.bitmap_index = 709, .adv_w = 128, .box_w = 3, .box_h = 6, .ofs_x = 2, .ofs_y = 5},
    {.bitmap_index = 712, .adv_w = 128, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 4},
    {.bitmap_index = 717, .adv_w = 128, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 724, .adv_w = 128, .box_w = 7, .box_h = 13, .ofs_x = 0, .ofs_y = -1},
    {.bitmap_index = 736, .adv_w = 128, .box_w = 7, .box_h = 13, .ofs_x = 0, .ofs_y = -1},
    {.bitmap_index = 748, .adv_w = 128, .box_w = 7, .box_h = 13, .ofs_x = 0, .ofs_y = -1},
    {.bitmap_index = 760, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 768, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 777, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 786, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 795, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 804, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 813, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 822, .adv_w = 128, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 831, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 840, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 849, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 858, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 867, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 876, .adv_w = 128, .box_w = 3, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 881, .adv_w = 128, .box_w = 3, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 886, .adv_w = 128, .box_w = 4, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 892, .adv_w = 128, .box_w = 5, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 900, .adv_w = 128, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 909, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 918, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 927, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 936, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 945, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 954, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 963, .adv_w = 128, .box_w = 6, .box_h = 6, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 968, .adv_w = 128, .box_w = 8, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 978, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 987, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 996, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1005, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1014, .adv_w = 128, .box_w = 7, .box_h = 12, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 1025, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1033, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1041, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1049, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1057, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1065, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1073, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1081, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1089, .adv_w = 128, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 1096, .adv_w = 128, .box_w = 6, .box_h = 9, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 1103, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1111, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1119, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1127, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1135, .adv_w = 128, .box_w = 3, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 1139, .adv_w = 128, .box_w = 3, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 1143, .adv_w = 128, .box_w = 4, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1148, .adv_w = 128, .box_w = 4, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1153, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1161, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1169, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1177, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1185, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1193, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1201, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1209, .adv_w = 128, .box_w = 5, .box_h = 7, .ofs_x = 1, .ofs_y = 1},
    {.bitmap_index = 1214, .adv_w = 128, .box_w = 7, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 1221, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1229, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1237, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1245, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1253, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 1262, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 1271, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 1280, .adv_w = 128, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 1288, .adv_w = 128, .box_w = 6, .box_h = 1, .ofs_x = 1, .ofs_y = 4},
    {.bitmap_index = 1289, .adv_w = 128, .box_w = 7, .box_h = 1, .ofs_x = 0, .ofs_y = 4},
    {.bitmap_index = 1290, .adv_w = 128, .box_w = 2, .box_h = 3, .ofs_x = 3, .ofs_y = 8},
    {.bitmap_index = 1291, .adv_w = 128, .box_w = 2, .box_h = 3, .ofs_x = 3, .ofs_y = 8},
    {.bitmap_index = 1292, .adv_w = 128, .box_w = 2, .box_h = 3, .ofs_x = 3, .ofs_y = -1},
    {.bitmap_index = 1293, .adv_w = 128, .box_w = 2, .box_h = 3, .ofs_x = 3, .ofs_y = 8},
    {.bitmap_index = 1294, .adv_w = 128, .box_w = 5, .box_h = 3, .ofs_x = 2, .ofs_y = 8},
    {.bitmap_index = 1296, .adv_w = 128, .box_w = 5, .box_h = 3, .ofs_x = 2, .ofs_y = 8},
    {.bitmap_index = 1298, .adv_w = 128, .box_w = 5, .box_h = 3, .ofs_x = 1, .ofs_y = -1},
    {.bitmap_index = 1300, .adv_w = 128, .box_w = 4, .box_h = 4, .ofs_x = 2, .ofs_y = 3},
    {.bitmap_index = 1302, .adv_w = 128, .box_w = 7, .box_h = 2, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 1304, .adv_w = 128, .box_w = 7, .box_h = 9, .ofs_x = 0, .ofs_y = 0}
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

const lv_font_t mono_d_label_14 = {
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = 14,
    .base_line = 2,
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = -1,
    .underline_thickness = 1,
    .dsc = &font_dsc,
    .fallback = NULL,
    .user_data = NULL,
};
