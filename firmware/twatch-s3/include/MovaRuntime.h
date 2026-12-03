#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#ifdef MOVA_TWATCH_2020_V3
#include "TWatch2020Board.h"
#else
#include <LilyGoLib.h>
#include <LV_Helper.h>
#endif

extern QueueHandle_t movaCommands;
extern QueueHandle_t movaUpdates;
struct MovaCommand { char json[2048]; };
struct MovaUpdate { String *json; };
void movaNetworkTask(void *);
void movaRender(const String &json);
void movaUiTick();
void movaSend(const String &json);
void movaRequestSetup();
