/* Input inventory probe — establishes empirically which inputs this board
 * actually has and which are reachable at runtime. Debugging aid, not the
 * app. Nothing here is designed against the datasheet: the part numbers most
 * listings give for this board describe the V1 revision and are wrong for V2
 * (see https://github.com/JonLaRue/waveshare-amoled-co5300-fix),
 * so every claim below has to be confirmed by pressing the thing and watching
 * the serial log.
 *
 * Unlike src/probe/ (which writes nothing, deliberately, so it can capture
 * factory PMIC state) this sketch does write: it enables the AXP2101 power-key
 * IRQs so presses latch somewhere readable.
 *
 * Flash, open the monitor at 115200, then exercise every input you can find:
 *   - press and hold BOOT
 *   - press/hold whatever side or tactile switches are on the board
 *   - short-press and long-press the power key, if there is one
 *   - tap, double-tap, long-press and swipe the screen in all four directions
 * Anything that produces a line is reachable. Anything that stays silent is
 * either not wired on this variant or needs configuration we haven't found.
 */
#include <Arduino.h>
#include <Wire.h>
#include <esp_system.h>

#include "XPowersLib.h"

#define PIN_I2C_SDA 15
#define PIN_I2C_SCL 14
#define PIN_TP_INT 21
#define CST816_ADDR 0x15

/* CST816 variants differ in what they report out of reset. Swipes usually work
 * untouched; double-tap and long-press generally need MotionMask (0xEC) and
 * IrqCtl (0xFA) set. Leave this at 0 for the first pass so we learn what the
 * chip does unconfigured — set to 1 and reflash if no 0x0B/0x0C codes appear.
 * The registers are volatile, so this is undone by a reset either way. */
#define CST816_ENABLE_EXTRA_GESTURES 0

/* Pins to watch for tactile switches. Excludes everything already spoken for:
 * 4-7/11/12 QSPI panel, 14/15 I2C, 19/20 USB, 21 touch INT, 26-37 flash + OPI
 * PSRAM. 0 is BOOT; 45/46 are strapping pins and may not have usable pulls. */
static const uint8_t WATCH_PINS[] = {0,  1,  2,  3,  8,  9,  10, 13, 16, 17, 18,
                                     38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48};
#define WATCH_COUNT (sizeof(WATCH_PINS) / sizeof(WATCH_PINS[0]))

static bool pin_watched[WATCH_COUNT];
static uint8_t pin_level[WATCH_COUNT];
static uint8_t pin_candidate[WATCH_COUNT];
static uint8_t pin_stable_count[WATCH_COUNT];

static XPowersPMU pmu;
static bool pmu_ok = false;

static bool touch_ok = false;
static bool touch_was_pressed = false;
static uint32_t last_heartbeat = 0;

/* ---------- I2C helpers ---------- */

static bool read_reg(uint8_t addr, uint8_t reg, uint8_t &val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)addr, 1) != 1) return false;
  val = Wire.read();
  return true;
}

static void scan_bus() {
  Serial.println("--- I2C scan ---");
  for (uint8_t a = 0x08; a < 0x78; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) Serial.printf("  found 0x%02X\n", a);
  }
}

/* ---------- GPIO watch ---------- */

/* A pin with nothing on it and no usable internal pull floats and would spam
 * the log with phantom presses. Sample each one first and only watch the ones
 * that hold a steady level; report the rest so they're visibly excluded rather
 * than silently missing. */
static void gpio_watch_init() {
  Serial.println("--- GPIO baseline (INPUT_PULLUP, 100ms stability check) ---");
  for (size_t i = 0; i < WATCH_COUNT; i++) pinMode(WATCH_PINS[i], INPUT_PULLUP);
  delay(20);

  uint8_t first[WATCH_COUNT];
  for (size_t i = 0; i < WATCH_COUNT; i++) first[i] = digitalRead(WATCH_PINS[i]);
  bool stable[WATCH_COUNT];
  for (size_t i = 0; i < WATCH_COUNT; i++) stable[i] = true;

  for (int pass = 0; pass < 50; pass++) {
    for (size_t i = 0; i < WATCH_COUNT; i++)
      if (digitalRead(WATCH_PINS[i]) != first[i]) stable[i] = false;
    delay(2);
  }

  for (size_t i = 0; i < WATCH_COUNT; i++) {
    const char *note = WATCH_PINS[i] == 0    ? " (BOOT)"
                       : WATCH_PINS[i] == 45 ? " (strapping)"
                       : WATCH_PINS[i] == 46 ? " (strapping)"
                                             : "";
    if (!stable[i]) {
      pin_watched[i] = false;
      Serial.printf("  GPIO%-2u unstable — floating, not watched%s\n", WATCH_PINS[i], note);
      continue;
    }
    pin_watched[i] = true;
    pin_level[i] = first[i];
    pin_candidate[i] = first[i];
    pin_stable_count[i] = 0;
    Serial.printf("  GPIO%-2u %s%s\n", WATCH_PINS[i], first[i] ? "HIGH" : "LOW", note);
  }
  Serial.println("  (a switch to ground reads HIGH idle, LOW pressed)");
}

/* 3 consecutive agreeing samples ~5ms apart = debounced edge. */
static void gpio_watch_poll() {
  for (size_t i = 0; i < WATCH_COUNT; i++) {
    if (!pin_watched[i]) continue;
    uint8_t now = digitalRead(WATCH_PINS[i]);
    if (now != pin_candidate[i]) {
      pin_candidate[i] = now;
      pin_stable_count[i] = 0;
      continue;
    }
    if (now == pin_level[i]) continue;
    if (++pin_stable_count[i] < 3) continue;
    pin_level[i] = now;
    pin_stable_count[i] = 0;
    Serial.printf("[gpio] GPIO%u %s%s\n", WATCH_PINS[i], now ? "RELEASED (HIGH)" : "PRESSED  (LOW)",
                  WATCH_PINS[i] == 0 ? "   <- BOOT button" : "");
  }
}

/* ---------- AXP2101 power key ---------- */

static void pmu_watch_init() {
  pmu_ok = pmu.begin(Wire, AXP2101_SLAVE_ADDRESS, PIN_I2C_SDA, PIN_I2C_SCL);
  Serial.printf("--- AXP2101 %s ---\n", pmu_ok ? "present" : "NOT FOUND");
  if (!pmu_ok) return;

  Serial.printf("  battery_connected=%d percent=%d charging=%d vbus=%d\n", pmu.isBatteryConnect(),
                pmu.getBatteryPercent(), pmu.isCharging(), pmu.isVbusIn());

  pmu.disableIRQ(XPOWERS_AXP2101_ALL_IRQ);
  pmu.clearIrqStatus();
  pmu.enableIRQ(XPOWERS_AXP2101_PKEY_SHORT_IRQ | XPOWERS_AXP2101_PKEY_LONG_IRQ |
                XPOWERS_AXP2101_PKEY_NEGATIVE_IRQ | XPOWERS_AXP2101_PKEY_POSITIVE_IRQ);
  Serial.println("  power-key IRQs enabled (short/long/press/release)");
}

static void pmu_watch_poll() {
  if (!pmu_ok) return;
  uint64_t status = pmu.getIrqStatus();
  if (status == 0) return;

  Serial.printf("[pmu] irq=0x%08X", (unsigned)status);
  if (pmu.isPekeyShortPressIrq()) Serial.print(" PEK_SHORT");
  if (pmu.isPekeyLongPressIrq()) Serial.print(" PEK_LONG");
  if (pmu.isPekeyNegativeIrq()) Serial.print(" PEK_PRESS");
  if (pmu.isPekeyPositiveIrq()) Serial.print(" PEK_RELEASE");
  Serial.println();
  pmu.clearIrqStatus();
}

/* ---------- CST816 touch + gestures ---------- */

static const char *gesture_name(uint8_t g) {
  switch (g) {
    case 0x00: return "none";
    case 0x01: return "SWIPE_UP";
    case 0x02: return "SWIPE_DOWN";
    case 0x03: return "SWIPE_LEFT";
    case 0x04: return "SWIPE_RIGHT";
    case 0x05: return "SINGLE_TAP?";
    case 0x0B: return "DOUBLE_TAP";
    case 0x0C: return "LONG_PRESS";
    default: return "UNKNOWN";
  }
}

static void touch_watch_init() {
  uint8_t chip_id = 0, fw_ver = 0;
  touch_ok = read_reg(CST816_ADDR, 0xA7, chip_id);
  Serial.printf("--- CST816 %s ---\n", touch_ok ? "present" : "NOT FOUND");
  if (!touch_ok) return;
  read_reg(CST816_ADDR, 0xA9, fw_ver);

  uint8_t motion_mask = 0, irq_ctl = 0;
  read_reg(CST816_ADDR, 0xEC, motion_mask);
  read_reg(CST816_ADDR, 0xFA, irq_ctl);
  Serial.printf("  chip_id=0x%02X fw=0x%02X MotionMask(0xEC)=0x%02X IrqCtl(0xFA)=0x%02X\n", chip_id,
                fw_ver, motion_mask, irq_ctl);

#if CST816_ENABLE_EXTRA_GESTURES
  Wire.beginTransmission(CST816_ADDR);
  Wire.write(0xEC);
  Wire.write(0x0B); /* EnDClick | EnConLR | EnConUD */
  Wire.endTransmission();
  Wire.beginTransmission(CST816_ADDR);
  Wire.write(0xFA);
  Wire.write(0x71); /* EnTouch | EnChange | EnMotion */
  Wire.endTransmission();
  Serial.println("  extra gestures enabled (MotionMask=0x0B IrqCtl=0x71)");
#else
  Serial.println("  reading unconfigured — see CST816_ENABLE_EXTRA_GESTURES");
#endif

  pinMode(PIN_TP_INT, INPUT_PULLUP);
}

static void touch_watch_poll() {
  if (!touch_ok) return;

  Wire.beginTransmission(CST816_ADDR);
  Wire.write(0x01);
  if (Wire.endTransmission(false) != 0) return;
  if (Wire.requestFrom((uint8_t)CST816_ADDR, (uint8_t)6) != 6) return;

  uint8_t gesture = Wire.read();
  uint8_t fingers = Wire.read() & 0x0F;
  uint8_t xH = Wire.read(), xL = Wire.read();
  uint8_t yH = Wire.read(), yL = Wire.read();
  uint16_t x = ((uint16_t)(xH & 0x0F) << 8) | xL;
  uint16_t y = ((uint16_t)(yH & 0x0F) << 8) | yL;

  bool pressed = fingers > 0 && fingers <= 5;
  if (pressed != touch_was_pressed) {
    touch_was_pressed = pressed;
    Serial.printf("[touch] %s x=%3u y=%3u gesture=0x%02X %s int=%d\n", pressed ? "DOWN" : "UP  ", x,
                  y, gesture, gesture_name(gesture), digitalRead(PIN_TP_INT));
  } else if (gesture != 0x00) {
    Serial.printf("[touch] gesture=0x%02X %s x=%3u y=%3u fingers=%u\n", gesture,
                  gesture_name(gesture), x, y, fingers);
  }
}

/* ---------- main ---------- */

/* This board has two tactile buttons, above and below the USB-C port. If one
 * of them is RESET it is not an input at all — it pulls the chip's enable line
 * and the sketch simply restarts, with no edge to catch. Printing the reset
 * reason makes that case obvious: a fresh banner reading EXT (or POWERON) is
 * the button being identified, not a crash. */
static void report_reset_reason() {
  esp_reset_reason_t r = esp_reset_reason();
  const char *name;
  switch (r) {
    case ESP_RST_POWERON: name = "POWERON — cold boot or RESET button"; break;
    case ESP_RST_EXT: name = "EXT — external reset, i.e. the RESET button"; break;
    case ESP_RST_SW: name = "SW — software restart"; break;
    case ESP_RST_PANIC: name = "PANIC — crash, not a button"; break;
    case ESP_RST_BROWNOUT: name = "BROWNOUT — power dip, not a button"; break;
    case ESP_RST_DEEPSLEEP: name = "DEEPSLEEP wake"; break;
    default: name = "other"; break;
  }
  Serial.printf("reset_reason=%d (%s)\n", (int)r, name);
}

static void heartbeat() {
  Serial.print("[idle] watched pins:");
  for (size_t i = 0; i < WATCH_COUNT; i++) {
    if (!pin_watched[i]) continue;
    Serial.printf(" %u=%u", WATCH_PINS[i], pin_level[i]);
  }
  Serial.printf(" | tp_int=%d\n", touch_ok ? digitalRead(PIN_TP_INT) : -1);
}

void setup() {
  Serial.begin(115200);
  delay(2000);
  Serial.println("\n===== INPUT PROBE =====");
  report_reset_reason();

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(100000);

  scan_bus();
  gpio_watch_init();
  pmu_watch_init();
  touch_watch_init();

  Serial.println("===== watching — press everything =====");
  last_heartbeat = millis();
}

void loop() {
  gpio_watch_poll();
  pmu_watch_poll();
  touch_watch_poll();

  if (millis() - last_heartbeat >= 5000) {
    last_heartbeat = millis();
    heartbeat();
  }
  delay(5);
}
