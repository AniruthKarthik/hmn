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

    while(1)
    {
        // PA6 pressed
        if(readPin('a', 6) == 0)
        {
            delay(50);
            while(readPin('a', 6) == 0);
            delay(50);

            if(step == 0)
            {
                // Correct first button
                step = 1;
            }
            else
            {
                // Wrong sequence
                for(int i = 0; i < 3; i++)
                {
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
        if(readPin('b', 10) == 0)
        {
            delay(50);
            while(readPin('b', 10) == 0);
            delay(50);

            if(step == 1)
            {
                // Correct password: PA6 -> PB10
                turnOn('c', 14);
                turnOn('b', 9);

                delay(3000);

                turnOff('c', 14);
                turnOff('b', 9);

                step = 0;
            }
            else
            {
                // Wrong sequence
                for(int i = 0; i < 3; i++)
                {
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