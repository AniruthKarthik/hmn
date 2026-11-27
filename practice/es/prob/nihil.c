#include "stm32f4xx.h"
#include <stdio.h>

volatile unsigned int adcval = 0;
volatile uint8_t blinkEnabled = 1;

// 1. DELAY
void delay_ms(uint32_t ms)
{
    for (uint32_t i = 0; i < ms * 8000; i++)
    {
        __NOP();
    }
}

// 2. I2C COMMUNICATION
void i2c(uint8_t d)
{
    while (I2C1->SR2 & (1U << 1));

    I2C1->CR1 |= (1U << 8);

    while (!(I2C1->SR1 & (1U << 0)));

    I2C1->DR = 78;

    while (!(I2C1->SR1 & (1U << 1)));

    (void)I2C1->SR2;

    I2C1->DR = d;

    while (!(I2C1->SR1 & (1U << 2)));

    I2C1->CR1 |= (1U << 9);
}

// 3. LCD FUNCTIONS
void lcd(uint8_t v, uint8_t rs)
{
    uint8_t n[2] = {v & 0xF0, v << 4};

    for (int i = 0; i < 2; i++)
    {
        i2c(n[i] | 12 | rs);
        delay_ms(1);
        i2c(n[i] | 8 | rs);
    }
}

void print(char *s)
{
    while (*s)
    {
        lcd(*s++, 1);
    }
}

// 4. ADC INTERRUPT
void ADC_IRQHandler(void)
{
    adcval = ADC1->DR;

    if (adcval < 512 && blinkEnabled)
    {
        SysTick->CTRL |= (1U << 0);
    }
    else
    {
        SysTick->CTRL &= ~(1U << 0);
        GPIOC->ODR |= (1U << 13);
    }
}

// 5. SYSTICK INTERRUPT
void SysTick_Handler(void)
{
    GPIOC->ODR ^= (1U << 13);
}

// 6. GPIO EXTERNAL INTERRUPT
void EXTI0_IRQHandler(void)
{
    if (EXTI->PR & (1U << 0))
    {
        EXTI->PR = (1U << 0);

        blinkEnabled ^= 1U;

        if (!blinkEnabled || adcval >= 512)
        {
            SysTick->CTRL &= ~(1U << 0);
            GPIOC->ODR |= (1U << 13);
        }
        else
        {
            SysTick->CTRL |= (1U << 0);
        }
    }
}

// 7. MAIN FUNCTION
int main(void)
{
    // A. ENABLE CLOCKS
    RCC->AHB1ENR |= (1U << 0);    // GPIOA
    RCC->AHB1ENR |= (1U << 1);    // GPIOB
    RCC->AHB1ENR |= (1U << 2);    // GPIOC

    RCC->APB2ENR |= (1U << 8);    // ADC1
    RCC->APB2ENR |= (1U << 14);   // SYSCFG

    // B. GPIO CONFIGURATION

    // PA0 INPUT (BUTTON)
    GPIOA->MODER &= ~(3U << 0);
    GPIOA->PUPDR &= ~(3U << 0);
    GPIOA->PUPDR |= (1U << 0);    // Pull-up

    // PA1 ANALOG (ADC CHANNEL 1)
    GPIOA->MODER &= ~(3U << 2);
    GPIOA->MODER |= (3U << 2);

    // PC13 OUTPUT (LED)
    GPIOC->MODER &= ~(3U << 26);
    GPIOC->MODER |= (1U << 26);

    // C. EXTERNAL INTERRUPT CONFIGURATION

    SYSCFG->EXTICR[0] &= ~(0xFU << 0);  // EXTI0 = PA0

    EXTI->IMR |= (1U << 0);             // Unmask EXTI0
    EXTI->FTSR |= (1U << 0);            // Falling edge
    EXTI->RTSR &= ~(1U << 0);           // Disable rising edge

    EXTI->PR = (1U << 0);               // Clear pending flag

    NVIC_EnableIRQ(EXTI0_IRQn);

    // D. ADC CONFIGURATION

    ADC1->CR1 &= ~(3U << 24);
    ADC1->CR1 |= (1U << 24);            // 10-bit resolution

    ADC1->SMPR2 |= (7U << 3);           // Channel 1, 480 cycles

    ADC1->SQR3 = 1;                     // Channel 1

    ADC1->CR1 |= (1U << 5);             // EOC interrupt

    ADC1->CR2 |= (1U << 1);             // Continuous mode

    // E. NVIC ADC INTERRUPT
    NVIC_EnableIRQ(ADC_IRQn);

    // F. SYSTICK CONFIGURATION

    SysTick->LOAD = 8000000U - 1;
    SysTick->VAL = 0;

    SysTick->CTRL = (1U << 1) | (1U << 2);

    // G. I2C GPIO CONFIGURATION

    RCC->APB1ENR |= (1U << 21);         // I2C1 clock

    GPIOB->MODER &= ~((3U << 12) | (3U << 14));
    GPIOB->MODER |= (2U << 12) | (2U << 14);

    GPIOB->OTYPER |= (1U << 6) | (1U << 7);

    GPIOB->PUPDR &= ~((3U << 12) | (3U << 14));
    GPIOB->PUPDR |= (1U << 12) | (1U << 14);

    GPIOB->AFR[0] &= ~((0xFU << 24) | (0xFU << 28));
    GPIOB->AFR[0] |= (4U << 24) | (4U << 28);

    // H. I2C CONFIGURATION

    I2C1->CR1 |= (1U << 15);
    I2C1->CR1 &= ~(1U << 15);

    I2C1->CR2 = 16;
    I2C1->CCR = 80;
    I2C1->TRISE = 17;

    I2C1->CR1 |= (1U << 0);

    // I. LCD INITIALISATION

    uint8_t init[] = {51, 50, 40, 12, 1};

    delay_ms(50);

    for (int i = 0; i < 5; i++)
    {
        lcd(init[i], 0);
        delay_ms(5);
    }

    lcd(128, 0);
    print("POT Value:");

    // J. START ADC

    ADC1->CR2 |= (1U << 0);             // ADC ON
    ADC1->CR2 |= (1U << 30);            // Start conversion

// K. INFINITE LOOP

    while (1)
    {
        char buf[8];

        unsigned int v = adcval;

        lcd(192, 0);

        sprintf(buf, "%4u", v);

        print(buf);

        delay_ms(500);
    }
}