/* LVGL 8.4 configuration for the AMOLED usage display.
 * Only overrides are listed; lv_conf_internal.h supplies every other default.
 * LV_COLOR_16_SWAP=0 matches Waveshare's own lv_conf.h for this board.
 */
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 16
#define LV_COLOR_16_SWAP 0

/* Let LVGL use the system allocator (spills into PSRAM when internal RAM is full) */
#define LV_MEM_CUSTOM 1

/* Drive lv_tick from esp_timer so no dedicated tick timer is needed.
 * esp_timer.h is plain C, safe to include from LVGL's C sources. */
#define LV_TICK_CUSTOM 1
#define LV_TICK_CUSTOM_INCLUDE "esp_timer.h"
#define LV_TICK_CUSTOM_SYS_TIME_EXPR ((uint32_t)(esp_timer_get_time() / 1000LL))

#define LV_DPI_DEF 130

/* montserrat_14 stays as LVGL's fallback default font. All UI text uses the
 * vendored bitmap fonts in src/fonts/ (Tiempos 56, Styrene 48/28, DejaVu
 * Mono 32). */
#define LV_FONT_MONTSERRAT_14 1

#endif /* LV_CONF_H */
