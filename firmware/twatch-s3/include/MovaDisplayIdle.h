#pragma once
#include <stdint.h>

// Only physical touch or a new alert extends the screen-on period.
// This clock is independent of LVGL activity, which the UI resets for dialogs.
class MovaDisplayIdle {
public:
  explicit MovaDisplayIdle(uint32_t timeout=60000):timeoutMs(timeout) {}
  void reset(uint32_t now) {lastActivity=now;sleeping=false;consumeTouch=false;}
  bool touch(bool pressed,uint32_t now) {
    if(!pressed) {consumeTouch=false;return false;}
    lastActivity=now;
    if(sleeping) {sleeping=false;consumeTouch=true;}
    return !consumeTouch;
  }
  bool sleepIfDue(uint32_t now) {
    if(sleeping || uint32_t(now-lastActivity)<timeoutMs)return false;
    sleeping=true;return true;
  }
  bool wake(uint32_t now) {
    lastActivity=now;
    const bool changed=sleeping;sleeping=false;return changed;
  }
  bool isSleeping() const {return sleeping;}
private:
  uint32_t timeoutMs,lastActivity=0;
  bool sleeping=false,consumeTouch=false;
};
