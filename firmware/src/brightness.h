#pragma once

#include <stdint.h>

/* Tap-cycled panel brightness (64/128/200/255), persisted in NVS.
 * brightness_init() loads the saved level and applies it — call after
 * display_init(). brightness_cycle() steps to the next level and saves. */
void brightness_init();
void brightness_cycle();
uint8_t brightness_get();
