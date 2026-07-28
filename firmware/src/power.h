#pragma once

/* AXP2101 PMIC battery readout. Call power_init() after display_init()
 * (which starts the shared I2C bus). */
void power_init();

/* Battery percent 0-100, or -1 when running on USB with no battery. */
int power_battery_pct();

bool power_charging();

/* The lower of the two buttons flanking the USB-C port is the PMIC's power
 * key, not a GPIO — the AXP2101 debounces it and classifies short vs long in
 * hardware, and latches the result as an IRQ. Poll this to drain one event.
 *
 * Do not build on LONG_PRESS without measuring: the AXP2101 also powers the
 * board off by itself once a press passes its power-off threshold (default
 * ~6s). LONG_PRESS arrives well before that, but the margin is the budget. */
enum class PekEvent { NONE, SHORT_PRESS, LONG_PRESS };
PekEvent power_pek_event();
