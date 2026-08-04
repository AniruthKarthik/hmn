#include "gpio.h"

/*----------------------------------
 MAIN TEST
----------------------------------*/
int main(void) {
  int time = 0;

  enableClock('b');
  enableClock('c');

  setOutput('c', 13);
  setOutput('c', 14);
  setOutput('b', 9);

  turnOff('c', 13);
  turnOff('c', 14);
  turnOff('b', 9);

  while (1) {
    delay(500);
    time += 500;

    // PC13 - every 500 ms
    toggle('c', 13);

    // PC14 - every 1000 ms
    if (time % 1000 == 0)
      toggle('c', 14);

    // PB9 - every 2000 ms
    if (time % 2000 == 0)
      toggle('b', 9);

    // Reset after common interval
    if (time == 2000)
      time = 0;
  }
}
