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

/*----------------------------------
 MAIN TEST
----------------------------------*/
int main(void)
{
    int time = 0;

    enableClock('b');
    enableClock('c');

    setOutput('c', 13);
    setOutput('c', 14);
    setOutput('b', 9);

    turnOff('c', 13);
    turnOff('c', 14);
    turnOff('b', 9);

    while(1)
    {
        delay(500);
        time += 500;

        // PC13 - every 500 ms
        toggle('c', 13);

        // PC14 - every 1000 ms
        if(time % 1000 == 0)
            toggle('c', 14);

        // PB9 - every 2000 ms
        if(time % 2000 == 0)
            toggle('b', 9);

        // Reset after common interval
        if(time == 2000)
            time = 0;
    }
}