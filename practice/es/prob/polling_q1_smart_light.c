/*
 * ==============================================================================
 * PRACTICE QUESTION 1 (POLLING VERSION - NO INTERRUPTS)
 * Smart Ambient Light Controller with Mode Toggle
 * ==============================================================================
 * PROBLEM STATEMENT:
 * Design an automatic ambient light monitoring system for STM32F401:
 * 1. ADC (Polling): Read an analog sensor (Potentiometer / LDR) on PA1
 *    (ADC1 Channel 1) by polling the EOC flag.
 * 2. Push-Button (Polling): Read PA0 (active-low with pull-up) via GPIO IDR.
 *    Toggle between AUTO mode (0) and MANUAL mode (1) on button press.
 * 3. LED Control:
 *    - In AUTO mode: If ADC < 2000 (Dark), blink PC13 LED. If >= 2000 (Bright),
 *      turn PC13 LED OFF.
 *    - In MANUAL mode: Keep PC13 LED continuously ON.
 * 4. I2C LCD Display: Update with:
 *    - Row 0: "ADC: <value> [DARK/BRT]"
 *    - Row 1: "MOD:<AUTO/MAN> L:<ON/OFF/BLK>"
 * ==============================================================================
 */

#include "stm32f4xx.h"
#include <stdio.h>

/* ==============================================================================
 * SECTION 1: ALREADY GIVEN IN FTP FILE (DO NOT EDIT THESE FUNCTIONS)
 * ============================================================================== */

#define PCF8574_ADDR 0x4E

void delay_ms(uint32_t ms) {
    for(uint32_t i = 0; i < ms * 8000; i++) {
        __NOP();
    }
}

void I2C1_Init(void) {
    RCC->AHB1ENR |= (1 << 1);   // Enable GPIOB clock
    RCC->APB1ENR |= (1 << 21);  // Enable I2C1 clock

    // Configure PB6, PB7 as AF4 (I2C1), open-drain, high speed, pull-up
    GPIOB->MODER &= ~((3 << 12) | (3 << 14));
    GPIOB->MODER |=  ((2 << 12) | (2 << 14));
    GPIOB->OTYPER |= (1 << 6) | (1 << 7);
    GPIOB->OSPEEDR |= (3 << 12) | (3 << 14);
    GPIOB->PUPDR   |= (1 << 12) | (1 << 14);
    GPIOB->AFR[0]  |= (4 << 24) | (4 << 28);

    // Reset I2C1
    I2C1->CR1 |= (1 << 15);
    I2C1->CR1 &= ~(1 << 15);

    // Configure I2C timing for PCLK1 = 16 MHz, Standard Mode (100 kHz)
    I2C1->CR2   = 16;
    I2C1->CCR   = 80;
    I2C1->TRISE = 17;

    I2C1->CR1 |= (1 << 0); // Enable I2C1
}

void I2C1_Write(uint8_t addr, uint8_t data) {
    while(I2C1->SR2 & (1 << 1));
    I2C1->CR1 |= (1 << 8);
    while(!(I2C1->SR1 & (1 << 0)));

    I2C1->DR = addr;
    while(!(I2C1->SR1 & (1 << 1)));
    (void)I2C1->SR2;

    while(!(I2C1->SR1 & (1 << 7)));
    I2C1->DR = data;

    while(!(I2C1->SR1 & (1 << 2)));
    I2C1->CR1 |= (1 << 9);
}

void LCD_SendCmd(uint8_t cmd) {
    uint8_t high = (cmd & 0xF0);
    uint8_t low  = ((cmd << 4) & 0xF0);

    I2C1_Write(PCF8574_ADDR, high | 0x0C);
    delay_ms(1);
    I2C1_Write(PCF8574_ADDR, high | 0x08);

    I2C1_Write(PCF8574_ADDR, low | 0x0C);
    delay_ms(1);
    I2C1_Write(PCF8574_ADDR, low | 0x08);
}

void LCD_SendData(uint8_t data) {
    uint8_t high = (data & 0xF0);
    uint8_t low  = ((data << 4) & 0xF0);

    I2C1_Write(PCF8574_ADDR, high | 0x0D);
    delay_ms(1);
    I2C1_Write(PCF8574_ADDR, high | 0x09);

    I2C1_Write(PCF8574_ADDR, low | 0x0D);
    delay_ms(1);
    I2C1_Write(PCF8574_ADDR, low | 0x09);
}

void LCD_Init(void) {
    delay_ms(50);
    LCD_SendCmd(0x33);
    LCD_SendCmd(0x32);
    LCD_SendCmd(0x28);
    LCD_SendCmd(0x0C);
    LCD_SendCmd(0x06);
    LCD_SendCmd(0x01);
    delay_ms(5);
}

void LCD_SetCursor(uint8_t row, uint8_t col) {
    uint8_t addr = (row == 0 ? 0x80 : 0xC0) + col;
    LCD_SendCmd(addr);
}

void LCD_Print(char *str) {
    while(*str) {
        LCD_SendData(*str++);
    }
}

/* ==============================================================================
 * SECTION 2: WRITE THIS YOURSELF (NOT GIVEN IN FTP)
 * Simpler Polling Implementation: No EXTI, No NVIC, No SysTick!
 * ============================================================================== */

#define DARK_THRESHOLD 2000

// -----------------------------------------------------------------------------
// GPIO Configuration: PA0 (Input Pull-up), PC13 (Output LED)
// -----------------------------------------------------------------------------
void GPIO_Init(void) {
    // Enable GPIOA and GPIOC clocks
    RCC->AHB1ENR |= (1 << 0) | (1 << 2);

    // PA0 -> Input mode (00)
    GPIOA->MODER &= ~(3 << (0 * 2));
    // PA0 -> Pull-up (01)
    GPIOA->PUPDR &= ~(3 << (0 * 2));
    GPIOA->PUPDR |=  (1 << (0 * 2));

    // PC13 -> Output mode (01)
    GPIOC->MODER &= ~(3 << (13 * 2));
    GPIOC->MODER |=  (1 << (13 * 2));

    // Initial state: LED OFF
    GPIOC->ODR &= ~(1 << 13);
}

// -----------------------------------------------------------------------------
// ADC1 Initialization (PA1 = Channel 1, Continuous Mode, Polling)
// -----------------------------------------------------------------------------
void ADC1_Init(void) {
    RCC->AHB1ENR |= (1 << 0);           // Enable GPIOA clock
    RCC->APB2ENR |= (1 << 8);           // Enable ADC1 clock

    // PA1 -> Analog Mode (11)
    GPIOA->MODER |= (3 << (1 * 2));

    ADC->CCR = 0;                       // Prescaler = PCLK2 / 2
    ADC1->CR1 = 0;                      // No interrupts enabled!
    ADC1->CR2 = 0;

    // Channel selection: PA1 = Channel 1
    ADC1->SQR3 = 1;                     // Channel 1
    ADC1->SQR1 = 0;                     // 1 conversion

    // Continuous conversion mode
    ADC1->CR2 |= (1 << 1);

    // Enable ADC peripheral
    ADC1->CR2 |= (1 << 0);
    while (!(ADC1->CR2 & (1 << 0)));    // Wait ready

    // Start conversion (SWSTART)
    ADC1->CR2 |= (1 << 30);
}

/* ==============================================================================
 * SECTION 3: MAIN PROGRAM (POLLING LOOP)
 * ============================================================================== */
int main(void) {
    char line0[17];
    char line1[17];

    uint16_t adcVal = 0;
    uint8_t  manualMode = 0;        // 0 = AUTO, 1 = MANUAL
    uint8_t  prevBtnState = 1;      // 1 = unpressed (due to pull-up)
    uint8_t  ledBlinkState = 0;
    uint8_t  loopCounter = 0;

    // Initialize LCD (given)
    I2C1_Init();
    LCD_Init();

    // Initialize user peripherals
    GPIO_Init();
    ADC1_Init();

    LCD_SendCmd(0x01); // Clear LCD
    delay_ms(5);

    while (1) {
        // ---------------------------------------------------------------------
        // 1. POLL THE BUTTON (PA0) WITH SIMPLE DEBOUNCE & EDGE DETECTION
        // ---------------------------------------------------------------------
        uint8_t currentBtn = (GPIOA->IDR & (1 << 0)) ? 1 : 0;

        // Detect falling edge: was unpressed (1), now pressed (0)
        if (prevBtnState == 1 && currentBtn == 0) {
            manualMode = !manualMode; // Toggle mode
            delay_ms(50);             // Debounce delay
        }
        prevBtnState = currentBtn;

        // ---------------------------------------------------------------------
        // 2. POLL ADC CONVERSION (Wait for EOC flag in SR)
        // ---------------------------------------------------------------------
        while (!(ADC1->SR & (1 << 1))); // Wait until EOC bit is set
        adcVal = ADC1->DR;              // Reading DR automatically clears EOC

        // ---------------------------------------------------------------------
        // 3. LED APPLICATION LOGIC
        // ---------------------------------------------------------------------
        uint8_t ledStatus = 0; // 0=OFF, 1=ON, 2=BLK

        if (manualMode) {
            // MANUAL MODE: Always ON
            GPIOC->ODR |= (1 << 13);
            ledStatus = 1;
        } else {
            // AUTO MODE: Control based on ADC threshold
            if (adcVal < DARK_THRESHOLD) {
                // Dark: Toggle LED for blinking
                ledBlinkState = !ledBlinkState;
                if (ledBlinkState)
                    GPIOC->ODR |= (1 << 13);
                else
                    GPIOC->ODR &= ~(1 << 13);
                ledStatus = 2; // BLK
            } else {
                // Bright: Turn OFF
                GPIOC->ODR &= ~(1 << 13);
                ledStatus = 0;
            }
        }

        // ---------------------------------------------------------------------
        // 4. UPDATE LCD DISPLAY
        // ---------------------------------------------------------------------
        snprintf(line0, sizeof(line0), "ADC:%-4u [%s]",
                 adcVal,
                 (adcVal < DARK_THRESHOLD) ? "DARK" : "BRT ");

        snprintf(line1, sizeof(line1), "MOD:%s L:%s",
                 manualMode ? "MAN " : "AUTO",
                 (ledStatus == 2) ? "BLK" : (ledStatus == 1 ? "ON " : "OFF"));

        LCD_SetCursor(0, 0);
        LCD_Print(line0);

        LCD_SetCursor(1, 0);
        LCD_Print(line1);

        delay_ms(250); // Controls loop speed & blink rate
    }
}

