#include "stm32f4xx.h"
#include <stddef.h>

// Enable GPIO Clock
void enableClock(char gpio) { RCC->AHB1ENR |= (1U << (gpio - 'a')); }

// Return GPIO Port
GPIO_TypeDef *getPort(char gpio) {
  switch (gpio) {
  case 'a':
    return GPIOA;
  case 'b':
    return GPIOB;
  case 'c':
    return GPIOC;
  case 'd':
    return GPIOD;
  case 'e':
    return GPIOE;
  default:
    return NULL;
  }
}

// Configure Output Pin
void setOutput(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return;

  port->MODER &= ~(3U << (pin * 2));
  port->MODER |= (1U << (pin * 2));
}

// Configure Input Pin
void setInput(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return;

  port->MODER &= ~(3U << (pin * 2));
}

// Turn Pin ON
//(PC13 handled as Active LOW)
void turnOn(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return;

  if (gpio == 'c' && pin == 13)
    port->ODR &= ~(1U << pin);
  else
    port->ODR |= (1U << pin);
}

// Turn Pin OFF
//(PC13 handled as Active LOW)
void turnOff(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return;

  if (gpio == 'c' && pin == 13)
    port->ODR |= (1U << pin);
  else
    port->ODR &= ~(1U << pin);
}

// Toggle Pin
//(PC13 handled separately)
void toggle(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return;

  if (gpio == 'c' && pin == 13) {
    if (port->ODR & (1U << pin))
      turnOn(gpio, pin);
    else
      turnOff(gpio, pin);
  } else {
    port->ODR ^= (1U << pin);
  }
}

// Read Input Pin
// Returns:
// 1 -> HIGH
// 0 -> LOW
uint8_t readPin(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return 0;

  return (port->IDR & (1U << pin)) ? 1 : 0;
}

int main(void) {
  enableClock('b');
  enableClock('c');

  setOutput('c', 13);
  setOutput('b', 9);

  while (1) {
    turnOn('c', 13);
    turnOff('b', 9);

    for (volatile uint32_t i = 0; i < 5000000; i++)
      ;

    turnOff('c', 13);
    turnOn('b', 9);

    for (volatile uint32_t i = 0; i < 5000000; i++)
      ;
  }
}
