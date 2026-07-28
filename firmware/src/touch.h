#pragma once

/* CST816 capacitive touch (I2C 0x15 on the shared Wire bus, INT on GPIO 21),
 * registered as an LVGL pointer indev. Call after display_init() — that
 * starts Wire, runs lv_init(), and releases the touch reset line (TCA9554
 * pin 0, pulsed together with the panel resets). */
void touch_init();
