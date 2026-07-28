#pragma once

#include <lvgl.h>

#define LCD_H_RES 368
#define LCD_V_RES 448

/* Initialize QSPI bus, CO5300 panel, and register the LVGL display driver.
 * Call once before any LVGL UI code; lv_init() is done inside. */
void display_init();

/* 0x00 (off) .. 0xFF (max). Sends CO5300 brightness command 0x51. */
void display_set_brightness(uint8_t level);
