#include "power.h"

#include <Wire.h>
#include "XPowersLib.h"

static XPowersPMU pmu;
static bool ok = false;

void power_init() {
  /* Wire is already begun by display_init on SDA15/SCL14 */
  ok = pmu.begin(Wire, AXP2101_SLAVE_ADDRESS, 15, 14);
  if (!ok) return;

  /* Power-key presses only latch if their IRQs are enabled. Nothing is wired
   * to the PMIC's IRQ output that we use — power_pek_event() polls the status
   * registers instead — but the enable is still what makes them latch. */
  pmu.disableIRQ(XPOWERS_AXP2101_ALL_IRQ);
  pmu.clearIrqStatus();
  pmu.enableIRQ(XPOWERS_AXP2101_PKEY_SHORT_IRQ | XPOWERS_AXP2101_PKEY_LONG_IRQ);
}

PekEvent power_pek_event() {
  if (!ok) return PekEvent::NONE;
  if (pmu.getIrqStatus() == 0) return PekEvent::NONE;

  /* Read both flags before clearing: clearIrqStatus() wipes the register the
   * isPekey*() helpers read back from. */
  bool shrt = pmu.isPekeyShortPressIrq();
  bool lng = pmu.isPekeyLongPressIrq();
  pmu.clearIrqStatus();

  if (lng) return PekEvent::LONG_PRESS;
  if (shrt) return PekEvent::SHORT_PRESS;
  return PekEvent::NONE;
}

int power_battery_pct() {
  if (!ok || !pmu.isBatteryConnect()) return -1;
  return pmu.getBatteryPercent();
}

bool power_charging() {
  return ok && pmu.isCharging();
}
