/* Read-only I2C probe — debugging aid for the dark-panel bug.
 *
 * Dumps AXP2101 PMIC registers (0x00-0x9F) and TCA9554 expander registers
 * (0x00-0x03), plus an I2C bus scan. Touches nothing: no writes to any
 * device, no display init. Flash immediately after the factory firmware has
 * run (without a power cycle) to capture the factory's PMIC configuration,
 * then again after a full unplug to capture power-on defaults; diff the two.
 */
#include <Arduino.h>
#include <Wire.h>

#define PIN_I2C_SDA 15
#define PIN_I2C_SCL 14
#define AXP2101_ADDR 0x34
#define TCA9554_ADDR 0x20

static bool read_reg(uint8_t addr, uint8_t reg, uint8_t &val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)addr, 1) != 1) return false;
  val = Wire.read();
  return true;
}

static void dump_device(const char *name, uint8_t addr, uint8_t from, uint8_t to) {
  Serial.printf("--- %s (0x%02X) regs 0x%02X..0x%02X ---\n", name, addr, from, to);
  for (uint16_t reg = from; reg <= to; reg += 16) {
    Serial.printf("%02X:", reg);
    for (uint8_t i = 0; i < 16 && reg + i <= to; i++) {
      uint8_t v;
      if (read_reg(addr, reg + i, v))
        Serial.printf(" %02X", v);
      else
        Serial.print(" --");
    }
    Serial.println();
  }
}

static void scan_bus() {
  Serial.println("--- I2C scan ---");
  for (uint8_t a = 0x08; a < 0x78; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) Serial.printf("  found 0x%02X\n", a);
  }
}

void setup() {
  Serial.begin(115200);
  delay(2000);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(100000);
}

void loop() {
  Serial.println("\n===== PROBE DUMP =====");
  scan_bus();
  dump_device("TCA9554", TCA9554_ADDR, 0x00, 0x03);
  dump_device("AXP2101", AXP2101_ADDR, 0x00, 0x9F);
  Serial.println("===== END DUMP =====");
  delay(3000);
}
