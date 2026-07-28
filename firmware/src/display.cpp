/* CO5300 AMOLED over QSPI + LVGL 8 display glue, using the Waveshare fork of
 * Arduino_GFX vendored in lib/GFX_Library_for_Arduino (v1.6.4).
 *
 * NOTE: this board is a hardware variant of the Waveshare
 * ESP32-S3-Touch-AMOLED-1.8. Its panel controller is a CO5300 (not the
 * SH8601 all Waveshare demos use) with the visible 368px sitting 16 columns
 * into the controller RAM, and its touch is CST816-family at I2C 0x15 (not
 * FT3168 at 0x38). Established by dumping the factory firmware's driver
 * strings and probing the live I2C bus.
 */
#include "display.h"

#include <Arduino.h>
#include <Wire.h>
#include "Arduino_GFX_Library.h"

#define PIN_LCD_CS 12
#define PIN_LCD_SCLK 11
#define PIN_LCD_SDIO0 4
#define PIN_LCD_SDIO1 5
#define PIN_LCD_SDIO2 6
#define PIN_LCD_SDIO3 7

static Arduino_DataBus *bus = new Arduino_ESP32QSPI(
    PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_SDIO0, PIN_LCD_SDIO1, PIN_LCD_SDIO2, PIN_LCD_SDIO3);
static Arduino_CO5300 *gfx = new Arduino_CO5300(
    bus, GFX_NOT_DEFINED /* RST */, 0 /* rotation */, LCD_H_RES, LCD_V_RES,
    16 /* col_offset1, measured: visible area starts at RAM column 16 */, 0, 0, 0);

static lv_disp_drv_t disp_drv;
static lv_disp_draw_buf_t disp_buf;

/* The panel's reset and power lines sit on a TCA9554 I2C expander (0x20).
 * The factory firmware drives pins 0,1,2 and 7 as outputs high (7 = panel
 * power); pulse the reset lines 0-2 low->high with 7 held high. */
#define TCA9554_ADDR 0x20
#define TCA9554_REG_OUTPUT 0x01
#define TCA9554_REG_CONFIG 0x03
#define PIN_I2C_SDA 15
#define PIN_I2C_SCL 14

static void tca9554_write(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(TCA9554_ADDR);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

static void panel_reset_via_expander() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  tca9554_write(TCA9554_REG_CONFIG, 0x78);  /* pins 0,1,2,7 as outputs */
  tca9554_write(TCA9554_REG_OUTPUT, 0x87);  /* all high (7 = panel power) */
  delay(20);
  tca9554_write(TCA9554_REG_OUTPUT, 0x80);  /* pulse resets low, keep power */
  delay(20);
  tca9554_write(TCA9554_REG_OUTPUT, 0x87);  /* release resets */
  delay(120);
}

/* The CO5300 misplaces partial window writes that start on odd columns/rows
 * (glyphs shear, stray pixel trails). Round every update area out to even
 * start / odd end, same as Waveshare's own LVGL port for this panel. */
static void rounder_cb(lv_disp_drv_t *, lv_area_t *area) {
  area->x1 &= ~1;
  area->y1 &= ~1;
  area->x2 |= 1;
  area->y2 |= 1;
}

static void flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
  uint32_t w = area->x2 - area->x1 + 1;
  uint32_t h = area->y2 - area->y1 + 1;
  gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)&color_p->full, w, h);
  lv_disp_flush_ready(drv);
}

void display_init() {
  panel_reset_via_expander();

  if (!gfx->begin()) {
    Serial.println("gfx->begin() failed!");
  }
  gfx->fillScreen(RGB565_BLACK);
  gfx->setBrightness(0xE6);

  lv_init();

  size_t buf_pixels = LCD_H_RES * LCD_V_RES / 10;
  lv_color_t *buf = (lv_color_t *)heap_caps_malloc(buf_pixels * sizeof(lv_color_t), MALLOC_CAP_DMA);
  assert(buf);
  lv_disp_draw_buf_init(&disp_buf, buf, nullptr, buf_pixels);

  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res = LCD_H_RES;
  disp_drv.ver_res = LCD_V_RES;
  disp_drv.flush_cb = flush_cb;
  disp_drv.rounder_cb = rounder_cb;
  disp_drv.draw_buf = &disp_buf;
  lv_disp_drv_register(&disp_drv);
}

void display_set_brightness(uint8_t level) {
  gfx->setBrightness(level);
}
