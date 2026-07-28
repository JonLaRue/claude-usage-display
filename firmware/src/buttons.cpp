#include "buttons.h"

#include <Arduino.h>

#include "brightness.h"
#include "power.h"
#include "ui.h"

#define PIN_BOOT 0

/* GPIO0 is a bare switch to ground, so it needs debouncing in software (the
 * power key does not — the PMIC does it).
 *
 * Act on the first edge and then ignore the pin for a lockout window, rather
 * than waiting for N agreeing samples. The sample-count approach was measured
 * to drop brisk taps outright: buttons_poll() runs from a 50ms LVGL timer, but
 * lv_timer_handler() itself takes 50-75ms, so three samples meant the button
 * had to be held 165-240ms before it counted at all. Triggering on the edge
 * responds within one poll, and the lockout still swallows contact bounce. */
#define BOOT_LOCKOUT_MS 200

static uint8_t boot_level = HIGH;
static uint32_t boot_lockout_until = 0;

void buttons_init() {
  /* GPIO0 is also the download-mode strapping pin: held across a reset it puts
   * the chip in the USB bootloader, which is why nothing here can act on a
   * hold-at-boot. As a plain runtime input it reads normally. */
  pinMode(PIN_BOOT, INPUT_PULLUP);
  boot_level = digitalRead(PIN_BOOT);
}

void buttons_poll() {
  uint32_t now_ms = millis();
  uint8_t now = digitalRead(PIN_BOOT);
  if (now != boot_level && (int32_t)(now_ms - boot_lockout_until) >= 0) {
    boot_level = now;
    boot_lockout_until = now_ms + BOOT_LOCKOUT_MS;
    /* Act on the press, not the release: a hold is still a single view change
     * because the level only transitions once. */
    if (now == LOW) ui_next_view();
  }

  switch (power_pek_event()) {
    case PekEvent::SHORT_PRESS: brightness_cycle(); break;
    /* Long press is deliberately unbound: the AXP2101 cuts power on a long
     * enough hold, so anything mapped here trains a habit that ends in the
     * board switching off. */
    case PekEvent::LONG_PRESS: break;
    case PekEvent::NONE: break;
  }
}
