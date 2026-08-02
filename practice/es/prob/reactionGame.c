#include "stm32f4xx.h"
#include "stddef.h"

/*----------------------------------
 Enable GPIO Clock
----------------------------------*/
void enableClock(char gpio)
{
    RCC->AHB1ENR |= (1U << (gpio - 'a'));
}


/*----------------------------------
 Get GPIO Port Pointer
----------------------------------*/
GPIO_TypeDef* getPort(char gpio)
{
    switch(gpio)
    {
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
void setOutput(char gpio, uint8_t pin)
{
    GPIO_TypeDef *port = getPort(gpio);

    if(port == NULL)
        return;

    // Clear mode bits
    port->MODER &= ~(3U << (pin * 2));

    // Output mode (01)
    port->MODER |= (1U << (pin * 2));
}


/*----------------------------------
 Configure GPIO as Input
----------------------------------*/
void setInput(char gpio, uint8_t pin)
{
    GPIO_TypeDef *port = getPort(gpio);

    if(port == NULL)
        return;

    // Input mode (00)
    port->MODER &= ~(3U << (pin * 2));
}


/*----------------------------------
 Enable Internal Pull-Up
----------------------------------*/
void setPullUp(char gpio, uint8_t pin)
{
    GPIO_TypeDef *port = getPort(gpio);

    if(port == NULL)
        return;

    // Clear PUPDR bits
    port->PUPDR &= ~(3U << (pin * 2));

    // Pull-up (01)
    port->PUPDR |= (1U << (pin * 2));
}


/*----------------------------------
 Enable Internal Pull-Down
----------------------------------*/
void setPullDown(char gpio, uint8_t pin)
{
    GPIO_TypeDef *port = getPort(gpio);

    if(port == NULL)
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
void turnOn(char gpio, uint8_t pin)
{
    GPIO_TypeDef *port = getPort(gpio);

    if(port == NULL)
        return;

    if(gpio == 'c' && pin == 13)
    {
        // LED ON
        port->ODR &= ~(1U << pin);
    }
    else
    {
        port->ODR |= (1U << pin);
    }
}


/*----------------------------------
 Turn OFF
PC13 LED is ACTIVE LOW
----------------------------------*/
void turnOff(char gpio, uint8_t pin)
{
    GPIO_TypeDef *port = getPort(gpio);

    if(port == NULL)
        return;

    if(gpio == 'c' && pin == 13)
    {
        // LED OFF
        port->ODR |= (1U << pin);
    }
    else
    {
        port->ODR &= ~(1U << pin);
    }
}


/*----------------------------------
 Toggle Output
PC13 handled correctly
----------------------------------*/
void toggle(char gpio, uint8_t pin)
{
    GPIO_TypeDef *port = getPort(gpio);

    if(port == NULL)
        return;

    if(gpio == 'c' && pin == 13)
    {
        if(port->ODR & (1U << pin))
            turnOn(gpio, pin);
        else
            turnOff(gpio, pin);
    }
    else
    {
        port->ODR ^= (1U << pin);
    }
}


/*----------------------------------
 Read GPIO Input

Returns:
1 = HIGH
0 = LOW
----------------------------------*/
uint8_t readPin(char gpio, uint8_t pin)
{
    GPIO_TypeDef *port = getPort(gpio);

    if(port == NULL)
        return 0;

    return (port->IDR & (1U << pin)) ? 1 : 0;
}
void delay(unsigned int ms)
{
    volatile unsigned long i;

    while(ms--)
    {
        for(i = 0; i < 1000; i++)
        {
            __NOP();
        }
    }
}


int main(void)
{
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

    while(1)
    {
        /*
         * Simple pseudo-random selection
         * selected = 0 -> PC14
         * selected = 1 -> PB9
         */
        seed++;
        selected = seed % 2;

        if(selected == 0)
            turnOn('c', 14);
        else
            turnOn('b', 9);

        // Wait until either button is pressed
        while(readPin('a', 6) == 1 &&
              readPin('b', 10) == 1);

        // Turn selected LED OFF
        turnOff('c', 14);
        turnOff('b', 9);

        /*
         * Check correct response
         */
        if((selected == 0 && readPin('a', 6) == 0) ||
           (selected == 1 && readPin('b', 10) == 0))
        {
            // Correct -> blink all LEDs once

            turnOn('c', 14);
            turnOn('b', 9);
            delay(500);

            turnOff('c', 14);
            turnOff('b', 9);
            delay(500);
        }
        else
        {
            // Wrong -> rapid blink 3 times

            for(int i = 0; i < 3; i++)
            {
                turnOn('c', 14);
                turnOn('b', 9);
                delay(150);

                turnOff('c', 14);
                turnOff('b', 9);
                delay(150);
            }
        }

        // Wait until buttons are released
        while(readPin('a', 6) == 0 ||
              readPin('b', 10) == 0);

        delay(500);
    }
}