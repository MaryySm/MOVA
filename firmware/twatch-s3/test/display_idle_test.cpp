#include "MovaDisplayIdle.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main() {
  MovaDisplayIdle screen;
  screen.reset(100);
  assert(!screen.sleepIfDue(60099));
  assert(screen.sleepIfDue(60100));
  assert(screen.isSleeping());
  assert(!screen.sleepIfDue(70000));

  // The entire contact that wakes the display must never activate a control.
  assert(!screen.touch(true,71000));
  assert(!screen.isSleeping());
  assert(!screen.touch(true,76000));
  assert(!screen.touch(false,76001));
  assert(screen.touch(true,77000));
  assert(!screen.touch(false,77001));
  assert(!screen.sleepIfDue(136999));
  assert(screen.sleepIfDue(137000));

  // A new alert wakes the screen, then inactivity still turns it off again.
  assert(screen.wake(140000));
  assert(!screen.wake(140000));
  assert(!screen.sleepIfDue(199999));
  assert(screen.sleepIfDue(200000));

  // A held finger counts as real activity even over a minute.
  screen.reset(0);
  for(uint32_t t=0;t<=90000;t+=1000) {
    assert(screen.touch(true,t));
    assert(!screen.sleepIfDue(t));
  }
  screen.touch(false,90001);
  assert(screen.sleepIfDue(150000));

  // Timers remain correct when the ESP32 millisecond counter wraps around.
  screen.reset(UINT32_MAX-30000);
  assert(!screen.sleepIfDue(29998));
  assert(screen.sleepIfDue(29999));
  puts("Display idle: timeout, touch consumption, alert wake and rollover OK");
}
