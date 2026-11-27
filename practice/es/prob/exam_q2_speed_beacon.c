/*
 * ==============================================================================
 * PRACTICE QUESTION 2: Variable-Speed Warning Beacon with Pause/Resume
 * ==============================================================================
 * PROBLEM STATEMENT:
 * Design an industrial warning beacon on STM32F401:
 * 1. ADC (EOC Interrupt): Read potentiometer voltage on PA1 (ADC1 Channel 1)
 *    using End-of-Conversion (EOC) interrupts.
 * 2. EXTI Interrupt: A push-button on PB10 (active-low with pull-up) configured
 *    with EXTI15_10 to toggle between RUN (1) and PAUSE (0).
 * 3. SysTick Interrupt (1 ms):
 *    - Dynamically calculate the flash interval from the ADC reading:
 *      flash_interval = 100 ms (fastest) to 1000 ms (slowest).
 *    - When RUNNING: Toggle LED on PB9 every 'flash_interval' milliseconds.
 *    - When PAUSED: Turn PB9 LED OFF.
 * 4. I2C LCD Display: Update every 250 ms with:
 *    - Row 0: "POT: <adcVal>  <volts>V"
 *    - Row 1: "T: <flash_interval>ms [RUN/PAUS]"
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
 * Topics: GPIO (PB9 LED, PB10 Button) + EXTI15_10 + ADC1 EOC + SysTick
 * ============================================================================== */

volatile uint16_t adcVal = 0;          // Updated by ADC_IRQHandler
volatile uint8_t  isRunning = 1;       // 1 = RUN, 0 = PAUSED (toggled by EXTI15_10)
volatile uint16_t currentDelayMs = 500;// Calculated blink rate

// -----------------------------------------------------------------------------
// GPIO Configuration: PB9 (Output LED), PB10 (Input Button Pull-up)
// -----------------------------------------------------------------------------
void GPIO_Init(void) {
    RCC->AHB1ENR |= (1 << 1);          // Enable GPIOB clock

    // PB9 -> Output (LED)
    GPIOB->MODER &= ~(3 << (9 * 2));
    GPIOB->MODER |=  (1 << (9 * 2));

    // PB10 -> Input (Pushbutton)
    GPIOB->MODER &= ~(3 << (10 * 2));
    // PB10 -> Pull-up
    GPIOB->PUPDR &= ~(3 << (10 * 2));
    GPIOB->PUPDR |=  (1 << (10 * 2));

    // Turn LED OFF initially
    GPIOB->ODR &= ~(1 << 9);
}

// -----------------------------------------------------------------------------
// EXTI15_10 Configuration for PB10 Pushbutton
// -----------------------------------------------------------------------------
void EXTI10_Init(void) {
    RCC->APB2ENR |= (1 << 14);          // Enable SYSCFG clock

    // Connect EXTI10 to GPIOB:
    // Pin 10 is located in EXTICR[2], shift = (10 - 8) * 4 = 8 bits
    // Port B = 0x01
    SYSCFG->EXTICR[2] &= ~(0xF << 8);
    SYSCFG->EXTICR[2] |=  (1 << 8);

    EXTI->IMR  |= (1 << 10);            // Unmask EXTI10 interrupt line
    EXTI->FTSR |= (1 << 10);            // Falling edge trigger (press down)
    EXTI->RTSR &= ~(1 << 10);           // Disable rising edge

    EXTI->PR = (1 << 10);               // Clear pending flag
    NVIC_EnableIRQ(EXTI15_10_IRQn);     // Enable EXTI15_10 vector in NVIC
}

// -----------------------------------------------------------------------------
// ADC1 Initialization with EOC Interrupt (PA1 = Channel 1)
// -----------------------------------------------------------------------------
void ADC1_Init(void) {
    RCC->AHB1ENR |= (1 << 0);           // Enable GPIOA clock
    RCC->APB2ENR |= (1 << 8);           // Enable ADC1 clock

    // PA1 -> Analog Mode (bits 3:2 = 11)
    GPIOA->MODER |= (3 << (1 * 2));

    ADC->CCR = 0;                       // Clock prescaler = PCLK2 / 2
    ADC1->CR1 = 0;
    ADC1->CR2 = 0;

    // Enable EOC Interrupt (Bit 5 in CR1)
    ADC1->CR1 |= (1 << 5);

    // Channel 1 selection in Sequence register
    ADC1->SQR3 = 1;                     // 1st conversion = Channel 1
    ADC1->SQR1 = 0;                     // 1 conversion in sequence

    // Continuous mode (Bit 1 in CR2)
    ADC1->CR2 |= (1 << 1);

    // Enable ADC IRQ in NVIC
    NVIC_EnableIRQ(ADC_IRQn);

    // Turn ADC ON (Bit 0 in CR2)
    ADC1->CR2 |= (1 << 0);
    while (!(ADC1->CR2 & (1 << 0)));    // Wait until ADC is powered up

    // Start conversion (Bit 30 = SWSTART)
    ADC1->CR2 |= (1 << 30);
}

// -----------------------------------------------------------------------------
// SysTick Timer Configuration (1 ms tick)
// -----------------------------------------------------------------------------
void SysTick_Init(void) {
    SysTick->LOAD = 16000 - 1;          // 1 ms tick at 16 MHz
    SysTick->VAL  = 0;
    SysTick->CTRL = (1 << 2) | (1 << 1) | (1 << 0);
}

/* ==============================================================================
 * SECTION 3: INTERRUPT SERVICE ROUTINES (ISRs)
 * ============================================================================== */

// ADC ISR: Read value upon conversion complete
void ADC_IRQHandler(void) {
    if (ADC1->SR & (1 << 1)) {
        adcVal = ADC1->DR;              // Reading DR clears EOC flag
        // Map 0..4095 to 100ms..1000ms blink rate
        currentDelayMs = 100 + (uint16_t)(((uint32_t)adcVal * 900U) / 4095U);
    }
}

// EXTI ISR for PB10: Toggle Pause/Resume state
void EXTI15_10_IRQHandler(void) {
    if (EXTI->PR & (1 << 10)) {
        EXTI->PR = (1 << 10);           // Clear pending flag by writing 1

        isRunning = !isRunning;         // Toggle RUN <-> PAUSE
        if (!isRunning) {
            GPIOB->ODR &= ~(1 << 9);    // Turn LED OFF when paused
        }
    }
}

// SysTick ISR: Variable rate LED blinker
void SysTick_Handler(void) {
    static uint16_t counter = 0;

    if (isRunning) {
        counter++;
        if (counter >= currentDelayMs) {
            counter = 0;
            GPIOB->ODR ^= (1 << 9);     // Toggle PB9 LED
        }
    } else {
        counter = 0;
        GPIOB->ODR &= ~(1 << 9);        // Ensure LED is OFF when paused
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
        uint16_t rawAdc = adcVal;
        uint16_t delayVal = currentDelayMs;
        uint8_t  runningState = isRunning;

        // Calculate voltage (0.00V to 3.30V)
        float volts = (rawAdc * 3.3f) / 4095.0f;

        // Line 0: "POT:2048  1.65V"
        snprintf(line0, sizeof(line0), "POT:%-4u %1.2fV", rawAdc, volts);

        // Line 1: "T: 500ms [RUN ]"
        snprintf(line1, sizeof(line1), "T:%-4ums [%s]",
                 delayVal,
                 runningState ? "RUN " : "PAUS");

        LCD_SetCursor(0, 0);
        LCD_Print(line0);

        LCD_SetCursor(1, 0);
        LCD_Print(line1);

        delay_ms(250); // Refresh rate
    }
}

