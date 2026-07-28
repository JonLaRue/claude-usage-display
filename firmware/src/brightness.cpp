/* Four-step brightness ramp cycled by tapping the screen, persisted in NVS.
 * Ported from clawdmeter-plus brightness.cpp; replaces the old time-based
 * night dimming which left the panel at 40/255 all evening. */
#include "brightness.h"

#include <Arduino.h>
#include <Preferences.h>

#include "display.h"

static const uint8_t LEVELS[] = {64, 128, 200, 255};
#define LEVELS_COUNT (sizeof(LEVELS) / sizeof(LEVELS[0]))
#define DEFAULT_IDX 2 /* 200 */

static uint8_t cur_idx = DEFAULT_IDX;

void brightness_init() {
  Preferences prefs;
  prefs.begin("clawdmeter", true);
  uint8_t saved_idx = prefs.getUChar("brt_idx", 0xFF);
  prefs.end();

  if (saved_idx < LEVELS_COUNT) cur_idx = saved_idx;
  display_set_brightness(LEVELS[cur_idx]);
  Serial.printf("Brightness init: level=%u (idx=%u)\n", LEVELS[cur_idx], cur_idx);
}

void brightness_cycle() {
  cur_idx = (cur_idx + 1) % LEVELS_COUNT;

  Preferences prefs;
  prefs.begin("clawdmeter", false);
  prefs.putUChar("brt_idx", cur_idx);
  prefs.end();

  display_set_brightness(LEVELS[cur_idx]);
  Serial.printf("Brightness cycled: level=%u (idx=%u)\n", LEVELS[cur_idx], cur_idx);
}

uint8_t brightness_get() {
  return LEVELS[cur_idx];
}
