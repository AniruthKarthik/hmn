#include "gpio.h"

int main(void) {
  int selected = 0;
  int seed = 0;

  enableClock('a');
  enableClock('b');
  enableClock('c');

  // LEDs
  setOutput('c', 14);
  setOutput('b', 9);

  // Buttons
  setInput('a', 6);
  setInput('b', 10);

  setPullUp('a', 6);
  setPullUp('b', 10);

  turnOff('c', 14);
  turnOff('b', 9);

  while (1) {
    /*
     * Simple pseudo-random selection
     * selected = 0 -> PC14
     * selected = 1 -> PB9
     */
    seed++;
    selected = seed % 2;

    if (selected == 0)
      turnOn('c', 14);
    else
      turnOn('b', 9);

    // Wait until either button is pressed
    while (readPin('a', 6) == 1 &&
           readPin('b', 10) == 1);

    // Turn selected LED OFF
    turnOff('c', 14);
    turnOff('b', 9);

    /*
     * Check correct response
     */
    if ((selected == 0 && readPin('a', 6) == 0) ||
        (selected == 1 && readPin('b', 10) == 0)) {
      // Correct -> blink all LEDs once

      turnOn('c', 14);
      turnOn('b', 9);
      delay(500);

      turnOff('c', 14);
      turnOff('b', 9);
      delay(500);
    } else {
      // Wrong -> rapid blink 3 times

      for (int i = 0; i < 3; i++) {
        turnOn('c', 14);
        turnOn('b', 9);
        delay(150);

        turnOff('c', 14);
        turnOff('b', 9);
        delay(150);
      }
    }

    // Wait until buttons are released
    while (readPin('a', 6) == 0 ||
           readPin('b', 10) == 0);

    delay(500);
  }
}