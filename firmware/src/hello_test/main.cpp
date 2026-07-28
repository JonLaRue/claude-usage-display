/* Display bring-up test for the CO5300 AMOLED variant of this board.
 *
 * The factory firmware dump proved this board (sold as Waveshare
 * ESP32-S3-Touch-AMOLED-1.8, actually a variant) uses a CO5300 panel
 * controller (not SH8601) and a CST816-family touch (0x15, not FT3168).
 * The factory also drives TCA9554 expander pins 0,1,2 AND 7 as outputs
 * high — pin 7 is the panel power (dsi_power). Built only by hellotest env.
 */
#include <Arduino.h>
#include <Wire.h>
#include "Arduino_GFX_Library.h"

#define LCD_SDIO0 4
#define LCD_SDIO1 5
#define LCD_SDIO2 6
#define LCD_SDIO3 7
#define LCD_SCLK 11
#define LCD_CS 12
#define LCD_WIDTH 368
#define LCD_HEIGHT 448

#define IIC_SDA 15
#define IIC_SCL 14
#define TCA9554_ADDR 0x20
#define TCA9554_REG_OUTPUT 0x01
#define TCA9554_REG_CONFIG 0x03

Arduino_DataBus *bus = new Arduino_ESP32QSPI(
    LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);

/* col_offset1 = 16: measured with the color-ruler build — the panel's 368
 * visible columns sit 16 columns into the CO5300's 480px RAM. */
Arduino_CO5300 *gfx = new Arduino_CO5300(
    bus, GFX_NOT_DEFINED /* RST */, 0 /* rotation */, LCD_WIDTH, LCD_HEIGHT,
    16 /* col_offset1 */, 0, 0, 0);

static void tca9554_write(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(TCA9554_ADDR);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

/* Match the factory state: pins 0,1,2,7 outputs, all high (pin 7 = panel
 * power); pulse the reset lines (0-2) low then high. */
static void panel_power_and_reset() {
  Wire.begin(IIC_SDA, IIC_SCL);
  tca9554_write(TCA9554_REG_CONFIG, 0x78);  /* 0,1,2,7 outputs */
  tca9554_write(TCA9554_REG_OUTPUT, 0x87);  /* all four high */
  delay(20);
  tca9554_write(TCA9554_REG_OUTPUT, 0x80);  /* pulse 0-2 low, keep 7 high */
  delay(20);
  tca9554_write(TCA9554_REG_OUTPUT, 0x87);  /* release resets */
  delay(120);
}

void setup(void) {
  Serial.begin(115200);
  delay(1500);
  Serial.println("[hello] CO5300 bring-up test");

  panel_power_and_reset();
  Serial.println("[hello] expander configured (0,1,2,7 out, 7 high)");

  if (!gfx->begin()) {
    Serial.println("[hello] gfx->begin() failed!");
  }
  Serial.println("[hello] gfx->begin() done");

  /* Verification: blue fill + 2px white border at the extreme edges. All
   * four white edges visible + no garbage strip = offset correct. */
  gfx->fillScreen(RGB565_BLUE);
  gfx->setBrightness(255);
  gfx->drawRect(0, 0, LCD_WIDTH, LCD_HEIGHT, RGB565_WHITE);
  gfx->drawRect(1, 1, LCD_WIDTH - 2, LCD_HEIGHT - 2, RGB565_WHITE);
  gfx->setCursor(40, 200);
  gfx->setTextColor(RGB565_WHITE);
  gfx->setTextSize(3, 3, 1);
  gfx->println("EDGE TEST");
  Serial.println("[hello] edge pattern drawn");
}

void loop() {
  Serial.println("[hello] loop alive");
  delay(1000);
}
