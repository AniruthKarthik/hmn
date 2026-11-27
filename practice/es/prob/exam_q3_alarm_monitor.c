/*
 * ==============================================================================
 * PRACTICE QUESTION 3: Latching Alarm System with Heartbeat and Acknowledge
 * ==============================================================================
 * PROBLEM STATEMENT:
 * Design a safety monitor for an analog channel on STM32F401:
 * 1. ADC (EOC Interrupt): Read an analog sensor on PA0 (ADC1 Channel 0)
 *    using End-of-Conversion (EOC) interrupts.
 * 2. Alarm Logic: If the ADC reading exceeds 3000 (Over-threshold condition),
 *    latch an ALARM state and turn ON the Alarm LED on PB9.
 * 3. EXTI Interrupt: A push-button on PB10 (EXTI15_10) serves as an "ALARM RESET / ACK"
 *    button. When pressed, if the ADC value has dropped back below 3000, the
 *    alarm resets and PB9 LED turns OFF.
 * 4. SysTick Interrupt (1 ms):
 *    - Generate a 1 Hz "Heartbeat" by toggling PC13 every 500 ms to indicate
 *      normal CPU activity.
 * 5. I2C LCD Display: Update every 300 ms with:
 *    - Row 0: "V:<volts>V ADC:<val>"
 *    - Row 1: "STATUS: <NORMAL / ALARM / ACKED>"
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
 * Topics: GPIO (PA0 Analog, PB9 Alarm LED, PB10 Button, PC13 Heartbeat)
 *         EXTI15_10 + ADC1 Channel 0 EOC Interrupt + SysTick Heartbeat
 * ============================================================================== */

#define ALARM_THRESHOLD 3000

volatile uint16_t adcVal = 0;       // Updated by ADC_IRQHandler
volatile uint8_t  alarmLatched = 0; // 0 = NORMAL, 1 = ALARM TRIGGERED
volatile uint8_t  alarmAcked = 0;   // 1 = Button pressed while still high

// -----------------------------------------------------------------------------
// GPIO Configuration
// PA0: Analog Input (ADC1_IN0)
// PB9: Alarm Output LED
// PB10: Reset Button (Input with pull-up)
// PC13: Heartbeat Output LED
// -----------------------------------------------------------------------------
void GPIO_Init(void) {
    // Enable GPIOA, GPIOB, GPIOC clocks
    RCC->AHB1ENR |= (1 << 0) | (1 << 1) | (1 << 2);

    // PA0 -> Analog mode (bits 1:0 = 11)
    GPIOA->MODER |= (3 << (0 * 2));

    // PB9 -> Output mode (bits 19:18 = 01)
    GPIOB->MODER &= ~(3 << (9 * 2));
    GPIOB->MODER |=  (1 << (9 * 2));

    // PB10 -> Input mode (bits 21:20 = 00)
    GPIOB->MODER &= ~(3 << (10 * 2));
    // PB10 -> Pull-up (bits 21:20 = 01)
    GPIOB->PUPDR &= ~(3 << (10 * 2));
    GPIOB->PUPDR |=  (1 << (10 * 2));

    // PC13 -> Output mode (bits 27:26 = 01)
    GPIOC->MODER &= ~(3 << (13 * 2));
    GPIOC->MODER |=  (1 << (13 * 2));

    // Initial LED states (OFF)
    GPIOB->ODR &= ~(1 << 9);
    GPIOC->ODR &= ~(1 << 13);
}

// -----------------------------------------------------------------------------
// EXTI15_10 Configuration for PB10 Reset Button
// -----------------------------------------------------------------------------
void EXTI10_Init(void) {
    RCC->APB2ENR |= (1 << 14);          // Enable SYSCFG clock

    // Map EXTI10 to GPIOB (Port B = 0x1 in EXTICR[2])
    SYSCFG->EXTICR[2] &= ~(0xF << 8);
    SYSCFG->EXTICR[2] |=  (1 << 8);

    EXTI->IMR  |= (1 << 10);            // Unmask EXTI10
    EXTI->FTSR |= (1 << 10);            // Falling edge (button press)
    EXTI->RTSR &= ~(1 << 10);

    EXTI->PR = (1 << 10);               // Clear pending
    NVIC_EnableIRQ(EXTI15_10_IRQn);
}

// -----------------------------------------------------------------------------
// ADC1 Initialization with EOC Interrupt (PA0 = Channel 0)
// -----------------------------------------------------------------------------
void ADC1_Init(void) {
    RCC->APB2ENR |= (1 << 8);           // Enable ADC1 clock

    ADC->CCR = 0;                       // Clock prescaler = PCLK2 / 2
    ADC1->CR1 = 0;
    ADC1->CR2 = 0;

    // Enable EOC Interrupt (Bit 5 in CR1)
    ADC1->CR1 |= (1 << 5);

    // Channel 0 in sequence
    ADC1->SQR3 = 0;                     // Channel 0
    ADC1->SQR1 = 0;                     // 1 conversion

    // Continuous mode (Bit 1 in CR2)
    ADC1->CR2 |= (1 << 1);

    NVIC_EnableIRQ(ADC_IRQn);

    // Enable ADC (Bit 0 in CR2)
    ADC1->CR2 |= (1 << 0);
    while (!(ADC1->CR2 & (1 << 0)));    // Wait until powered on

    // Start conversion (Bit 30 in CR2)
    ADC1->CR2 |= (1 << 30);
}

// -----------------------------------------------------------------------------
// SysTick Configuration (1 ms tick for Heartbeat)
// -----------------------------------------------------------------------------
void SysTick_Init(void) {
    SysTick->LOAD = 16000 - 1;          // 1 ms tick
    SysTick->VAL  = 0;
    SysTick->CTRL = (1 << 2) | (1 << 1) | (1 << 0);
}

/* ==============================================================================
 * SECTION 3: INTERRUPT SERVICE ROUTINES (ISRs)
 * ============================================================================== */

// ADC ISR: Monitors sensor and triggers latching alarm
void ADC_IRQHandler(void) {
    if (ADC1->SR & (1 << 1)) {
        adcVal = ADC1->DR;              // Reading DR clears EOC

        // Over-threshold condition: latch alarm
        if (adcVal > ALARM_THRESHOLD) {
            alarmLatched = 1;
            GPIOB->ODR |= (1 << 9);     // Turn ON Alarm LED
        }
    }
}

// EXTI ISR for PB10: Alarm Acknowledge / Reset
void EXTI15_10_IRQHandler(void) {
    if (EXTI->PR & (1 << 10)) {
        EXTI->PR = (1 << 10);           // Clear flag by writing 1

        if (alarmLatched) {
            if (adcVal < ALARM_THRESHOLD) {
                // Safe level: reset alarm completely
                alarmLatched = 0;
                alarmAcked = 0;
                GPIOB->ODR &= ~(1 << 9);// Alarm LED OFF
            } else {
                // Still dangerous: acknowledge that user saw it, but keep LED ON
                alarmAcked = 1;
            }
        }
    }
}

// SysTick ISR: 1 Hz Heartbeat LED on PC13
void SysTick_Handler(void) {
    static uint16_t hbCounter = 0;

    hbCounter++;
    if (hbCounter >= 500) {             // Toggle every 500 ms (1 Hz full cycle)
        hbCounter = 0;
        GPIOC->ODR ^= (1 << 13);        // Toggle Heartbeat LED
    }
}

/* ==============================================================================
 * SECTION 4: MAIN PROGRAM
 * ============================================================================== */
int main(void) {
    char line0[17];
    char line1[17];

    // Initialize LCD (given)
    I2C1_Init();
    LCD_Init();

    // Initialize user peripherals
    GPIO_Init();
    EXTI10_Init();
    SysTick_Init();
    ADC1_Init();

    LCD_SendCmd(0x01); // Clear display
    delay_ms(5);

    while (1) {
        uint16_t currentVal = adcVal;
        uint8_t  latched = alarmLatched;
        uint8_t  acked   = alarmAcked;

        float volts = (currentVal * 3.3f) / 4095.0f;

        // Line 0: "V:2.45V ADC:3040"
        snprintf(line0, sizeof(line0), "V:%1.2fV ADC:%-4u", volts, currentVal);

        // Line 1: Status message
        if (!latched) {
            snprintf(line1, sizeof(line1), "STATUS: NORMAL  ");
        } else if (acked) {
            snprintf(line1, sizeof(line1), "STATUS: ACK/HIGH");
        } else {
            snprintf(line1, sizeof(line1), "STATUS: !ALARM! ");
        }

        LCD_SetCursor(0, 0);
        LCD_Print(line0);

        LCD_SetCursor(1, 0);
        LCD_Print(line1);

        delay_ms(300);
    }
}

