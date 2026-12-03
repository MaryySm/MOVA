#include "MovaRuntime.h"

QueueHandle_t movaCommands;
QueueHandle_t movaUpdates;

void movaSend(const String &json) {
  MovaCommand command{};
  if (json.length() >= sizeof(command.json)) return;
  json.toCharArray(command.json, sizeof(command.json));
  xQueueSend(movaCommands, &command, 0);
}

void setup() {
  Serial.begin(115200);
  // Boot directly into MOVA; the vendor's factory menu is not launched.
  watch.disableBootDisplay();
  watch.begin();
  watch.setBrightness(110);
  beginLvglHelper();
  movaCommands = xQueueCreate(6, sizeof(MovaCommand));
  movaUpdates = xQueueCreate(2, sizeof(MovaUpdate));
  movaRender("{\"online\":false,\"message\":\"Iniciando MOVA…\"}");
  xTaskCreatePinnedToCore(movaNetworkTask, "mova-network", 14000, nullptr, 1, nullptr, 0);
}

void loop() {
  MovaUpdate update;
  if (xQueueReceive(movaUpdates, &update, 0) == pdTRUE) {
    movaRender(*update.json);
    delete update.json;
  }
  movaUiTick();
  static uint32_t lastBattery = 0;
  if (millis() - lastBattery > 60000) {
    lastBattery = millis();
    const int battery = watch.getBatteryPercent();
    if (battery >= 0 && battery <= 100) {
      movaSend("{\"action\":\"telemetry\",\"battery\":" + String(battery) + "}");
    }
  }
  lv_timer_handler();
#ifdef MOVA_TWATCH_2020_V3
  watch.tickDisplayPower();
#endif
  delay(5);
}
