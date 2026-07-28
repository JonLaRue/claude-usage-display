/* Minimal CST816 reader (FocalTech-style register layout), interrupt-flagged
 * and drained from the LVGL indev callback. Ported from the clawdmeter-plus
 * waveshare_amoled_18 touch HAL, CST816 path only:
 *   reg 0x02:        low nibble = active finger count
 *   reg 0x03 / 0x04: X1 high (low nibble) + X1 low
 *   reg 0x05 / 0x06: Y1 high (low nibble) + Y1 low
 */
#include "touch.h"

#include <Arduino.h>
#include <Wire.h>
#include <lvgl.h>

#include "display.h"

#define CST816_ADDR 0x15
#define PIN_TP_INT 21

static volatile bool touch_data_ready = false;
static volatile bool touch_pressed = false;
static volatile uint16_t touch_x = 0;
static volatile uint16_t touch_y = 0;

static lv_indev_drv_t indev_drv;

static void IRAM_ATTR touch_isr() {
  touch_data_ready = true;
}

static void touch_read_regs() {
  Wire.beginTransmission(CST816_ADDR);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) { touch_pressed = false; return; }
  if (Wire.requestFrom((uint8_t)CST816_ADDR, (uint8_t)5) != 5) { touch_pressed = false; return; }
  uint8_t fingers = Wire.read() & 0x0F;
  uint8_t xH = Wire.read();
  uint8_t xL = Wire.read();
  uint8_t yH = Wire.read();
  uint8_t yL = Wire.read();
  if (fingers == 0 || fingers > 5) {
    touch_pressed = false;
    return;
  }
  uint16_t x = ((uint16_t)(xH & 0x0F) << 8) | xL;
  uint16_t y = ((uint16_t)(yH & 0x0F) << 8) | yL;
  touch_x = x < LCD_H_RES ? x : LCD_H_RES - 1;
  touch_y = y < LCD_V_RES ? y : LCD_V_RES - 1;
  touch_pressed = true;
}

static void indev_read_cb(lv_indev_drv_t *, lv_indev_data_t *data) {
  if (touch_data_ready) {
    touch_data_ready = false;
    touch_read_regs();
  }
  data->point.x = touch_x;
  data->point.y = touch_y;
  data->state = touch_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void touch_init() {
  /* Verify the controller answers (chip-id register 0xA7). */
  Wire.beginTransmission(CST816_ADDR);
  Wire.write(0xA7);
  if (Wire.endTransmission(false) == 0 &&
      Wire.requestFrom((uint8_t)CST816_ADDR, (uint8_t)1) == 1) {
    Serial.printf("Touch CST816 ID=0x%02X\n", Wire.read());
  } else {
    Serial.println("Touch CST816 ID read failed");
  }

  pinMode(PIN_TP_INT, INPUT_PULLUP);
  attachInterrupt(PIN_TP_INT, touch_isr, FALLING);

  lv_indev_drv_init(&indev_drv);
  indev_drv.type = LV_INDEV_TYPE_POINTER;
  indev_drv.read_cb = indev_read_cb;
  lv_indev_drv_register(&indev_drv);
}
