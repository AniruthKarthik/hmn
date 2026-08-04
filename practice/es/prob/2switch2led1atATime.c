#include "gpio.h"

int main(void) {
  enableClock('a');
  enableClock('b');
  enableClock('c');

  // LEDs
  setOutput('c', 14);
  setOutput('b', 9);

  // Switches
  setInput('a', 6);
  setInput('b', 10);

  // IMPORTANT: switches use pull-up
  setPullUp('a', 6);
  setPullUp('b', 10);

  // Initially LEDs OFF
  turnOff('c', 14);
  turnOff('b', 9);

  while (1) {
    // PA6 pressed
    if (readPin('a', 6) == 0) {
      turnOn('c', 14);
      turnOff('b', 9);

      delay(50);

      // Wait for button release
      while (readPin('a', 6) == 0)
        ;

      delay(50);
    }

    // PB10 pressed
    if (readPin('b', 10) == 0) {
      turnOff('c', 14);
      turnOn('b', 9);

      delay(50);

      // Wait for button release
      while (readPin('b', 10) == 0)
        ;

      delay(50);
    }
  }
}
