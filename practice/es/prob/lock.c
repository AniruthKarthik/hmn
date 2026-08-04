#include "gpio.h"

int main(void) {
  int step = 0;

  enableClock('a');
  enableClock('b');
  enableClock('c');

  // LEDs
  setOutput('c', 14);
  setOutput('b', 9);

  // Switches
  setInput('a', 6);
  setInput('b', 10);

  // Pull-ups
  setPullUp('a', 6);
  setPullUp('b', 10);

  // Initially OFF
  turnOff('c', 14);
  turnOff('b', 9);

  while (1) {
    // PA6 pressed
    if (readPin('a', 6) == 0) {
      delay(50);
      while (readPin('a', 6) == 0);
      delay(50);

      if (step == 0) {
        // Correct first button
        step = 1;
      } else {
        // Wrong sequence
        for (int i = 0; i < 3; i++) {
          turnOn('c', 14);
          turnOn('b', 9);
          delay(500);

          turnOff('c', 14);
          turnOff('b', 9);
          delay(500);
        }

        step = 0;
      }
    }

    // PB10 pressed
    if (readPin('b', 10) == 0) {
      delay(50);
      while (readPin('b', 10) == 0);
      delay(50);

      if (step == 1) {
        // Correct password: PA6 -> PB10
        turnOn('c', 14);
        turnOn('b', 9);

        delay(3000);

        turnOff('c', 14);
        turnOff('b', 9);

        step = 0;
      } else {
        // Wrong sequence
        for (int i = 0; i < 3; i++) {
          turnOn('c', 14);
          turnOn('b', 9);
          delay(500);

          turnOff('c', 14);
          turnOff('b', 9);
          delay(500);
        }

        step = 0;
      }
    }
  }
}