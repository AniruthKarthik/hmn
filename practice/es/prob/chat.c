#include "stm32f4xx.h"
#include <stdio.h>

#define PCF8574_ADDR 0x4E

// (Given LCD & I2C functions remain identical here)
void delay_ms(uint32_t ms);
void I2C1_Init(void);
void I2C1_Write(uint8_t addr, uint8_t data);
void LCD_SendCmd(uint8_t cmd);
void LCD_SendData(uint8_t data);
void LCD_Init(void);
void LCD_SetCursor(uint8_t row, uint8_t col);
void LCD_Print(char *str);

volatile int data = 0;
volatile int allow = 0;
char message[20] = "l/s on";
char blank[20]   = "           ";

void GPIO_Init(void) {
    RCC->AHB1ENR |= (1 << 0) | (1 << 1); // Enable GPIOA & GPIOB clocks

    // PA0 -> Analog
    GPIOA->MODER |= (3 << 0);

    // PB9 -> Output (LED)
    GPIOB->MODER &= ~(3 << 18);
    GPIOB->MODER |=  (1 << 18);

    // PB10 -> Input Pull-Up (Button)
    GPIOB->MODER &= ~(3 << 20);
    GPIOB->PUPDR &= ~(3 << 20);
    GPIOB->PUPDR |=  (1 << 20);
}

void ADC1_Init(void) {
    RCC->APB2ENR |= (1 << 8);
    ADC1->CR1 = (1 << 5);               // Enable EOC Interrupt (EOCIE)
    ADC1->SQR3 = 0;                      // PA0 (Channel 0)
    ADC1->CR2 = (1 << 1) | (1 << 0);     // Continuous mode + Enable ADC
    NVIC_EnableIRQ(ADC_IRQn);            // Enable ADC interrupt in NVIC
    ADC1->CR2 |= (1 << 30);              // Start conversion (SWSTART)
}

void EXTI10_Init(void) {
    RCC->APB2ENR |= (1 << 14);          // Enable SYSCFG
    SYSCFG->EXTICR[2] &= ~(0xF << 8);
    SYSCFG->EXTICR[2] |=  (1 << 8);      // Map EXTI10 to GPIOB (Port B = 1)

    EXTI->IMR  |= (1 << 10);            // Unmask line 10
    EXTI->FTSR |= (1 << 10);            // Falling edge trigger
    EXTI->PR    = (1 << 10);            // Clear pending flag
    NVIC_EnableIRQ(EXTI15_10_IRQn);     // Enable in NVIC
}

void SysTick_Init(void) {
    SysTick->LOAD = 16000 - 1;          // 1 ms at 16 MHz
    SysTick->VAL  = 0;
    SysTick->CTRL = 7;                  // 7 = Processor clock + TICKINT enabled + Counter enabled
}

int main(void) {
    char buf[16];

    I2C1_Init();
    LCD_Init();
    GPIO_Init();
    EXTI10_Init();
    SysTick_Init();
    ADC1_Init();

    LCD_SendCmd(0x01);

    while (1) {
        if (allow) {
            LCD_SetCursor(0, 0);
            LCD_Print(message);

            LCD_SetCursor(1, 0);
            sprintf(buf, "%4d", data);
            LCD_Print(buf);
        } else {
            LCD_SetCursor(0, 0);
            LCD_Print("ADC Off");

            LCD_SetCursor(1, 0);
            LCD_Print(blank);
        }
        delay_ms(200);
    }
}

// ---------------- Interrupt Handlers ----------------
void EXTI15_10_IRQHandler(void) {
    if (EXTI->PR & (1 << 10)) {
        EXTI->PR = (1 << 10);
        allow = !allow;
        if (!allow) GPIOB->ODR &= ~(1 << 9);
    }
}

void ADC_IRQHandler(void) {
    if (ADC1->SR & (1 << 1)) {
        data = ADC1->DR;
    }
}

void SysTick_Handler(void) {
    static uint16_t counter = 0;
    if (allow) {
        if (data > 512) {
            if (++counter >= 250) {
                counter = 0;
                GPIOB->ODR ^= (1 << 9);
            }
        } else {
            GPIOB->ODR |= (1 << 9);
            counter = 0;
        }
    } else {
        GPIOB->ODR &= ~(1 << 9);
        counter = 0;
    }
}