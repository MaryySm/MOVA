#ifdef MOVA_TWATCH_2020_V3
#include "TWatch2020Board.h"
#include "MovaDisplayIdle.h"
#include <TFT_eSPI.h>
#include <Wire.h>
#include <XPowersLib.h>
#include <TouchDrvFT6X36.hpp>

namespace {
TFT_eSPI display;
XPowersAXP202 power;
TouchDrvFT6X36 touch;
bool touchReady=false;
MovaDisplayIdle displayIdle;
uint8_t screenBrightness=110;
lv_disp_draw_buf_t drawBuffer;
lv_disp_drv_t displayDriver;
lv_indev_drv_t touchDriver;
constexpr size_t bufferPixels=240*24;
lv_color_t *bufferA=nullptr, *bufferB=nullptr;

void flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels) {
  if(displayIdle.isSleeping()) {lv_disp_flush_ready(driver);return;}
  const uint32_t width=area->x2-area->x1+1, height=area->y2-area->y1+1;
  display.startWrite();
  display.setAddrWindow(area->x1,area->y1,width,height);
  display.pushColors(reinterpret_cast<uint16_t *>(pixels),width*height,true);
  display.endWrite();
  lv_disp_flush_ready(driver);
}
void wakePanel() {
  display.writecommand(TFT_SLPOUT);
  delay(120); // ST7789 sleep-out recovery interval.
  display.writecommand(TFT_DISPON);
  lv_obj_invalidate(lv_scr_act());
  lv_disp_trig_activity(nullptr);
  ledcWrite(3,screenBrightness);
  Serial.println("MOVA: pantalla encendida");
}
void readTouch(lv_indev_drv_t *,lv_indev_data_t *data) {
  int16_t x=0,y=0;
  const bool pressed=touchReady && touch.getPoint(&x,&y);
  const bool wasSleeping=displayIdle.isSleeping();
  const bool deliverTouch=displayIdle.touch(pressed,millis());
  if(wasSleeping && pressed)wakePanel();
  if(deliverTouch) {
    data->state=LV_INDEV_STATE_PR;
    data->point.x=constrain(x,0,239);data->point.y=constrain(y,0,239);
  } else data->state=LV_INDEV_STATE_REL;
}
}

Mova2020Board watch;

bool Mova2020Board::begin() {
  Wire.begin(21,22);
  if(!power.init(Wire,21,22)) {
    Serial.println("MOVA: AXP202 no detectado; revisa el modelo del reloj.");
    return false;
  }
  // LDO2 supplies the LCD; V3 backlight uses GPIO15. Keep factory charge settings.
  power.setLDO2Voltage(3300);power.enableLDO2();
  power.enableBattDetection();power.enableBattVoltageMeasure();
  power.disableLDO3(); // unused audio/auxiliary supply in this MOVA build
  power.disableLDO4();
  pinMode(4,OUTPUT);digitalWrite(4,LOW); // vibration motor initially off
  ledcSetup(3,1000,8);ledcAttachPin(15,3);ledcWrite(3,0);
  display.init();display.setRotation(2);display.fillScreen(TFT_BLACK);
  // FT6336 capacitive touch controller: dedicated I2C bus and V3 reset pin.
  pinMode(14,OUTPUT);digitalWrite(14,LOW);delay(10);digitalWrite(14,HIGH);delay(150);
  Wire1.begin(23,32);
  touchReady=touch.begin(Wire1,FT6X36_SLAVE_ADDRESS,23,32);
  displayIdle.reset(millis());
  Serial.printf("MOVA: T-Watch 2020 V3; AXP202 OK; tactil %s; PSRAM %u bytes\n",
      touchReady?"OK":"no detectado",ESP.getPsramSize());
  return touchReady;
}

void Mova2020Board::setBrightness(uint8_t value) {
  screenBrightness=value;
  if(!displayIdle.isSleeping())ledcWrite(3,value);
}
void Mova2020Board::tickDisplayPower() {
  if(!touchReady)return; // Never blank a display that cannot be woken by touch.
  if(!displayIdle.sleepIfDue(millis()))return;
  ledcWrite(3,0);
  display.writecommand(TFT_DISPOFF);
  display.writecommand(TFT_SLPIN);
  Serial.println("MOVA: pantalla apagada tras un minuto sin interaccion");
}
void Mova2020Board::wakeDisplay() {
  if(displayIdle.wake(millis()))wakePanel();
}
int Mova2020Board::getBatteryPercent() {return power.getBatteryPercent();}

void beginLvglHelper() {
  lv_init();
  bufferA=static_cast<lv_color_t *>(ps_malloc(bufferPixels*sizeof(lv_color_t)));
  bufferB=static_cast<lv_color_t *>(ps_malloc(bufferPixels*sizeof(lv_color_t)));
  if(!bufferA)bufferA=static_cast<lv_color_t *>(malloc(bufferPixels*sizeof(lv_color_t)));
  if(!bufferB)bufferB=static_cast<lv_color_t *>(malloc(bufferPixels*sizeof(lv_color_t)));
  if(!bufferA || !bufferB) {
    Serial.println("MOVA: memoria insuficiente para la pantalla.");
    while(true)delay(1000);
  }
  lv_disp_draw_buf_init(&drawBuffer,bufferA,bufferB,bufferPixels);
  lv_disp_drv_init(&displayDriver);
  displayDriver.hor_res=240;displayDriver.ver_res=240;
  displayDriver.flush_cb=flush;displayDriver.draw_buf=&drawBuffer;
  lv_disp_drv_register(&displayDriver);
  lv_indev_drv_init(&touchDriver);
  touchDriver.type=LV_INDEV_TYPE_POINTER;touchDriver.read_cb=readTouch;
  lv_indev_drv_register(&touchDriver);
}
#endif
