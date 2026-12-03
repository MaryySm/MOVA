#pragma once
#include <Arduino.h>
#include <lvgl.h>

// Board-specific implementation behind the existing MOVA UI/network interface.
class Mova2020Board {
public:
  void disableBootDisplay() {}
  bool begin();
  void setBrightness(uint8_t value);
  void tickDisplayPower();
  void wakeDisplay();
  int getBatteryPercent();
};
extern Mova2020Board watch;
void beginLvglHelper();
