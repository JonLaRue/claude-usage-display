#pragma once

#include <lvgl.h>

/* Bitmap fonts vendored from clawdmeter-plus and footer-patched from LVGL 9
 * to LVGL 8 (see NOTICE.md). ASCII 0x20-0x7E; font_mono_32 additionally
 * covers the spinner glyphs (U+00B7, U+2026, U+2722/2733/2736/273B/273D). */
extern const lv_font_t font_tiempos_56;  /* title */
extern const lv_font_t font_styrene_48;  /* card percentages */
extern const lv_font_t font_styrene_28;  /* pills, reset captions */
extern const lv_font_t font_mono_32;     /* bottom status line */
