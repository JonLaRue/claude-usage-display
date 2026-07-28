#include <Arduino.h>
#include <lvgl.h>

#include "brightness.h"
#include "buttons.h"
#include "config.h"
#include "display.h"
#include "net.h"
#include "power.h"
#include "touch.h"
#include "ui.h"

static void tick_ui(lv_timer_t *) {
  ui_tick();
}

static void poll_buttons(lv_timer_t *) {
  buttons_poll();
}

static void log_status(lv_timer_t *) {
  UsageData d;
  bool have = net_get_usage(d);
  Serial.printf("[m3] state=%d have_data=%d session=%d%% weekly=%d%% battery=%d heap=%u\n",
                (int)net_state(), have, d.session_pct, d.weekly_pct,
                power_battery_pct(), (unsigned)ESP.getFreeHeap());
}

void setup() {
  Serial.begin(115200);
  /* Drop serial output instead of blocking on it. This board is USB-CDC, and
   * when it is plugged in but no application has the port open, nothing drains
   * the TX ring buffer: HWCDC then waits tx_timeout_ms (100) up to
   * max_consec_timeouts (20) times, so one printf can stall for two seconds.
   * Every log call here runs inside an LVGL timer, so that stall lands
   * directly on lv_timer_handler() and the UI goes choppy — the symptom is
   * invisible while a serial monitor is attached, because then it drains. */
  Serial.setTxTimeoutMs(0);
  display_init();
  brightness_init();
  touch_init();
  power_init();
  buttons_init(); /* after power_init: the power key is read through the PMIC */
  ui_init();
  net_init();
  lv_timer_create(tick_ui, 1000, nullptr);
  lv_timer_create(poll_buttons, 50, nullptr);
  lv_timer_create(log_status, 5000, nullptr);
  Serial.println("M3: boot complete");
}

void loop() {
  lv_timer_handler();
  delay(5);
}
