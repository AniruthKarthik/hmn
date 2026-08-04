#ifndef GPIO_H
#define GPIO_H

#include "stddef.h"
#include "stm32f4xx.h"
#include <stdint.h>

/*----------------------------------
 Enable GPIO Clock
----------------------------------*/
void enableClock(char gpio) { RCC->AHB1ENR |= (1U << (gpio - 'a')); }

/*----------------------------------
 Get GPIO Port Pointer
----------------------------------*/
GPIO_TypeDef *getPort(char gpio) {
  switch (gpio) {
  case 'a': return GPIOA;
  case 'b': return GPIOB;
  case 'c': return GPIOC;
  case 'd': return GPIOD;
  case 'e': return GPIOE;
  default:  return NULL;
  }
}

/*----------------------------------
 Configure GPIO as Output
----------------------------------*/
void setOutput(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return;

  // Clear mode bits
  port->MODER &= ~(3U << (pin * 2));

  // Output mode (01)
  port->MODER |= (1U << (pin * 2));
}

/*----------------------------------
 Configure GPIO as Input
----------------------------------*/
void setInput(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return;

  // Input mode (00)
  port->MODER &= ~(3U << (pin * 2));
}

/*----------------------------------
 Enable Internal Pull-Up
----------------------------------*/
void setPullUp(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return;

  // Clear PUPDR bits
  port->PUPDR &= ~(3U << (pin * 2));

  // Pull-up (01)
  port->PUPDR |= (1U << (pin * 2));
}

/*----------------------------------
 Enable Internal Pull-Down
----------------------------------*/
void setPullDown(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return;

  // Clear PUPDR bits
  port->PUPDR &= ~(3U << (pin * 2));

  // Pull-down (10)
  port->PUPDR |= (2U << (pin * 2));
}

/*----------------------------------
 Turn ON
 PC13 LED is ACTIVE LOW
----------------------------------*/
void turnOn(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return;

  if (gpio == 'c' && pin == 13) {
    // LED ON
    port->ODR &= ~(1U << pin);
  } else {
    port->ODR |= (1U << pin);
  }
}

/*----------------------------------
 Turn OFF
 PC13 LED is ACTIVE LOW
----------------------------------*/
void turnOff(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return;

  if (gpio == 'c' && pin == 13) {
    // LED OFF
    port->ODR |= (1U << pin);
  } else {
    port->ODR &= ~(1U << pin);
  }
}

/*----------------------------------
 Toggle Output
 PC13 handled correctly
----------------------------------*/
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

/*----------------------------------
 Read GPIO Input

 Returns:
 1 = HIGH
 0 = LOW
----------------------------------*/
uint8_t readPin(char gpio, uint8_t pin) {
  GPIO_TypeDef *port = getPort(gpio);

  if (port == NULL)
    return 0;

  return (port->IDR & (1U << pin)) ? 1 : 0;
}

/*----------------------------------
 Software Delay (~ms)
----------------------------------*/
void delay(unsigned int ms) {
  volatile unsigned long i;

  while (ms--) {
    for (i = 0; i < 1000; i++) {
      __NOP();
    }
  }
}

#endif /* GPIO_H */
