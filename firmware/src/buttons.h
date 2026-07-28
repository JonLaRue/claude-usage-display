#pragma once

/* The two tactile buttons flanking the USB-C port. Measured, not taken from
 * the datasheet — see https://github.com/JonLaRue/waveshare-amoled-co5300-fix:
 *
 *   above the port  = BOOT on GPIO0, active low, no hardware debounce
 *                     -> cycles the UI view
 *   below the port  = the AXP2101 power key, debounced and classified by the
 *                     PMIC (see power.h)
 *                     -> cycles brightness
 *
 * Neither button resets the board. Call buttons_init() after power_init(),
 * which owns the PMIC, then buttons_poll() from a timer.
 */
void buttons_init();

/* Drains both buttons and dispatches. Cheap, but it does one small I2C read
 * per call for the power key, so keep the caller's period modest (~50ms). */
void buttons_poll();
