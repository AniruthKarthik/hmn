/*
 * ==============================================================================
 * PRACTICE QUESTION 3 (POLLING VERSION - NO INTERRUPTS)
 * Latching Alarm System with Heartbeat and Acknowledge
 * ==============================================================================
 * PROBLEM STATEMENT:
 * Design a safety monitor for an analog channel on STM32F401:
 * 1. ADC (Polling): Read an analog sensor on PA0 (ADC1 Channel 0) by polling EOC.
 * 2. Alarm Logic: If ADC reading > 3000, latch an ALARM state and turn ON PB9 LED.
 * 3. Push-Button (Polling): Read PB10 (active-low with pull-up) via GPIO IDR.
 *    Acts as "ALARM RESET / ACK". When pressed, if the ADC value has dropped
 *    below 3000, the alarm resets and PB9 LED turns OFF.
 * 4. Heartbeat LED: Toggle PC13 LED periodically to indicate normal CPU execution.
 * 5. I2C LCD Display: Update with:
 *    - Row 0: "V:<volts>V ADC:<val>"
 *    - Row 1: "STATUS: <NORMAL / ALARM / ACK/HIGH>"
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

#define ALARM_THRESHOLD 3000

// -----------------------------------------------------------------------------
// GPIO Configuration:
// PA0: Analog Input (ADC1 Channel 0)
// PB9: Alarm Output LED
// PB10: Reset Button (Input with pull-up)
// PC13: Heartbeat Output LED
// -----------------------------------------------------------------------------
void GPIO_Init(void) {
    // Enable GPIOA, GPIOB, GPIOC clocks
    RCC->AHB1ENR |= (1 << 0) | (1 << 1) | (1 << 2);

    // PA0 -> Analog mode (11)
    GPIOA->MODER |= (3 << (0 * 2));

    // PB9 -> Output mode (01)
    GPIOB->MODER &= ~(3 << (9 * 2));
    GPIOB->MODER |=  (1 << (9 * 2));

    // PB10 -> Input mode (00)
    GPIOB->MODER &= ~(3 << (10 * 2));
    // PB10 -> Pull-up (01)
    GPIOB->PUPDR &= ~(3 << (10 * 2));
    GPIOB->PUPDR |=  (1 << (10 * 2));

    // PC13 -> Output mode (01)
    GPIOC->MODER &= ~(3 << (13 * 2));
    GPIOC->MODER |=  (1 << (13 * 2));

    // Initial LED states (OFF)
    GPIOB->ODR &= ~(1 << 9);
    GPIOC->ODR &= ~(1 << 13);
}

// -----------------------------------------------------------------------------
// ADC1 Initialization (PA0 = Channel 0, Continuous Mode, Polling)
// -----------------------------------------------------------------------------
void ADC1_Init(void) {
    RCC->APB2ENR |= (1 << 8);           // Enable ADC1 clock

    ADC->CCR = 0;                       // Clock prescaler = PCLK2 / 2
    ADC1->CR1 = 0;                      // No interrupts!
    ADC1->CR2 = 0;

    // Channel 0 in sequence
    ADC1->SQR3 = 0;                     // Channel 0
    ADC1->SQR1 = 0;                     // 1 conversion

    // Continuous mode
    ADC1->CR2 |= (1 << 1);

    // Enable ADC
    ADC1->CR2 |= (1 << 0);
    while (!(ADC1->CR2 & (1 << 0)));    // Wait until powered on

    // Start conversion
    ADC1->CR2 |= (1 << 30);
}

/* ==============================================================================
 * SECTION 3: MAIN PROGRAM (POLLING LOOP)
 * ============================================================================== */
int main(void) {
    char line0[17];
    char line1[17];

    uint16_t adcVal = 0;
    uint8_t  alarmLatched = 0;          // 0 = NORMAL, 1 = ALARM
    uint8_t  alarmAcked   = 0;          // 1 = Acked while still high
    uint8_t  prevBtnState = 1;          // 1 = unpressed
    uint8_t  heartbeatState = 0;

    // Initialize LCD (given)
    I2C1_Init();
    LCD_Init();

    // Initialize user peripherals
    GPIO_Init();
    ADC1_Init();

    LCD_SendCmd(0x01); // Clear display
    delay_ms(5);

    while (1) {
        // ---------------------------------------------------------------------
        // 1. POLL ADC CONVERSION (Wait for EOC flag)
        // ---------------------------------------------------------------------
        while (!(ADC1->SR & (1 << 1))); // Wait for EOC
        adcVal = ADC1->DR;              // Reading DR clears EOC

        // Check if analog value exceeds threshold -> Latch Alarm
        if (adcVal > ALARM_THRESHOLD) {
            alarmLatched = 1;
            GPIOB->ODR |= (1 << 9);      // Turn ON Alarm LED
        }

        // ---------------------------------------------------------------------
        // 2. POLL PB10 RESET / ACK BUTTON
        // ---------------------------------------------------------------------
        uint8_t currentBtn = (GPIOB->IDR & (1 << 10)) ? 1 : 0;

        // Button press detected (falling edge)
        if (prevBtnState == 1 && currentBtn == 0) {
            if (alarmLatched) {
                if (adcVal < ALARM_THRESHOLD) {
                    // Voltage is back to safe level: fully clear alarm
                    alarmLatched = 0;
                    alarmAcked = 0;
                    GPIOB->ODR &= ~(1 << 9); // Turn OFF Alarm LED
                } else {
                    // Still above threshold: mark as acknowledged
                    alarmAcked = 1;
                }
            }
            delay_ms(50); // Debounce
        }
        prevBtnState = currentBtn;

        // ---------------------------------------------------------------------
        // 3. HEARTBEAT LED (Toggle PC13 every loop iteration)
        // ---------------------------------------------------------------------
        heartbeatState = !heartbeatState;
        if (heartbeatState)
            GPIOC->ODR |= (1 << 13);
        else
            GPIOC->ODR &= ~(1 << 13);

        // ---------------------------------------------------------------------
        // 4. DISPLAY ON LCD
        // ---------------------------------------------------------------------
        float volts = (adcVal * 3.3f) / 4095.0f;

        // Line 0: "V:2.45V ADC:3040"
        snprintf(line0, sizeof(line0), "V:%1.2fV ADC:%-4u", volts, adcVal);

        // Line 1: Status
        if (!alarmLatched) {
            snprintf(line1, sizeof(line1), "STATUS: NORMAL  ");
        } else if (alarmAcked) {
            snprintf(line1, sizeof(line1), "STATUS: ACK/HIGH");
        } else {
            snprintf(line1, sizeof(line1), "STATUS: !ALARM! ");
        }

        LCD_SetCursor(0, 0);
        LCD_Print(line0);

        LCD_SetCursor(1, 0);
        LCD_Print(line1);

        delay_ms(250); // Loop delay
    }
}

