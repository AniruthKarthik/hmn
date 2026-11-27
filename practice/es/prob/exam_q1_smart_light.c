/*
 * ==============================================================================
 * PRACTICE QUESTION 1: Smart Ambient Light Controller with Mode Toggle
 * ==============================================================================
 * PROBLEM STATEMENT:
 * Design an automatic ambient light monitoring system for STM32F401:
 * 1. ADC (EOC Interrupt): Read an analog sensor (Potentiometer / LDR) on PA1
 *    (ADC1 Channel 1) using End-of-Conversion (EOC) interrupts.
 * 2. EXTI Interrupt: A push-button on PA0 (active-low with pull-up) configured
 *    with EXTI0 to toggle between two modes: AUTO mode (0) and MANUAL mode (1).
 * 3. SysTick Interrupt (1 ms):
 *    - In AUTO mode: If the sensor reading is below 2000 (Dark condition),
 *      blink the LED on PC13 at 2 Hz (toggle every 250 ms) using SysTick.
 *      If >= 2000 (Bright), turn the LED OFF.
 *    - In MANUAL mode: Keep the PC13 LED continuously ON.
 * 4. I2C LCD Display: Update the LCD every 300 ms with:
 *    - Row 0: "ADC: <value> [DARK/BRT]"
 *    - Row 1: "MODE:<AUTO/MAN> L:<ON/OFF/BLK>"
 * ==============================================================================
 */

#include "stm32f4xx.h"
#include <stdio.h>

/* ==============================================================================
 * SECTION 1: ALREADY GIVEN IN FTP FILE (DO NOT EDIT THESE FUNCTIONS)
 * The FTP code will provide PCF8574 I2C + HD44780 LCD driver functions.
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
 * Topics: GPIO + EXTI + ADC EOC Interrupt + SysTick Interrupt + Application Logic
 * ============================================================================== */

// Global volatile variables shared across ISRs
volatile uint16_t adcVal = 0;       // Updated by ADC_IRQHandler
volatile uint8_t  manualMode = 0;   // Toggled by EXTI0_IRQHandler (0=AUTO, 1=MANUAL)
volatile uint8_t  ledState = 0;     // 0=OFF, 1=ON, 2=BLINKING (for LCD status)
volatile uint32_t msTicks = 0;      // Incremented every 1 ms by SysTick_Handler

#define DARK_THRESHOLD 2000

// -----------------------------------------------------------------------------
// GPIO Configuration: PA0 (Input Pull-up), PC13 (Output LED)
// -----------------------------------------------------------------------------
void GPIO_Init(void) {
    // Enable GPIOA (bit 0) and GPIOC (bit 2) clocks
    RCC->AHB1ENR |= (1 << 0) | (1 << 2);

    // PA0 -> Input mode (MODER bits 1:0 = 00)
    GPIOA->MODER &= ~(3 << (0 * 2));
    // PA0 -> Pull-up (PUPDR bits 1:0 = 01)
    GPIOA->PUPDR &= ~(3 << (0 * 2));
    GPIOA->PUPDR |=  (1 << (0 * 2));

    // PC13 -> Output mode (MODER bits 27:26 = 01)
    GPIOC->MODER &= ~(3 << (13 * 2));
    GPIOC->MODER |=  (1 << (13 * 2));

    // Initial state: LED OFF (PC13 is driven low or high based on board active-level)
    GPIOC->ODR &= ~(1 << 13);
}

// -----------------------------------------------------------------------------
// EXTI0 Configuration for PA0 Push-button
// -----------------------------------------------------------------------------
void EXTI0_Init(void) {
    RCC->APB2ENR |= (1 << 14);           // Enable SYSCFG clock

    SYSCFG->EXTICR[0] &= ~(0xF << 0);    // Connect EXTI0 to Port A (0000)

    EXTI->IMR  |= (1 << 0);              // Unmask EXTI0 interrupt line
    EXTI->FTSR |= (1 << 0);              // Trigger on Falling Edge (button press)
    EXTI->RTSR &= ~(1 << 0);             // Disable Rising Edge

    EXTI->PR = (1 << 0);                 // Clear pending flag
    NVIC_EnableIRQ(EXTI0_IRQn);          // Enable EXTI0 in NVIC
}

// -----------------------------------------------------------------------------
// ADC1 Initialization with EOC Interrupt (PA1 = Channel 1, Continuous Mode)
// -----------------------------------------------------------------------------
void ADC1_Init(void) {
    RCC->AHB1ENR |= (1 << 0);            // Enable GPIOA clock
    RCC->APB2ENR |= (1 << 8);            // Enable ADC1 clock

    // PA1 -> Analog Mode (MODER bits 3:2 = 11)
    GPIOA->MODER |= (3 << (1 * 2));

    ADC->CCR = 0;                        // Prescaler = PCLK2 / 2
    ADC1->CR1 = 0;
    ADC1->CR2 = 0;

    // Enable EOC (End-of-Conversion) Interrupt: Bit 5 of CR1
    ADC1->CR1 |= (1 << 5);

    // Channel selection: PA1 = Channel 1 in 1st conversion of sequence
    ADC1->SQR3 = 1;                      // 1st conversion = Channel 1
    ADC1->SQR1 = 0;                      // 1 conversion in sequence (length = 0 + 1)

    // Continuous conversion mode: Bit 1 of CR2
    ADC1->CR2 |= (1 << 1);

    // Enable ADC interrupt in NVIC
    NVIC_EnableIRQ(ADC_IRQn);

    // Enable ADC peripheral: Bit 0 of CR2
    ADC1->CR2 |= (1 << 0);
    while (!(ADC1->CR2 & (1 << 0)));     // Wait until ADC is ready

    // Start conversion: Bit 30 of CR2 (SWSTART)
    ADC1->CR2 |= (1 << 30);
}

// -----------------------------------------------------------------------------
// SysTick Timer Configuration (1 ms tick using 16 MHz HSI clock)
// -----------------------------------------------------------------------------
void SysTick_Init(void) {
    // 16 MHz / 1000 Hz = 16000 cycles for 1 ms
    SysTick->LOAD = 16000 - 1;
    SysTick->VAL  = 0;
    // CLKSOURCE = Processor clock (bit 2), TICKINT = Enable (bit 1), ENABLE (bit 0)
    SysTick->CTRL = (1 << 2) | (1 << 1) | (1 << 0);
}

/* ==============================================================================
 * SECTION 3: INTERRUPT SERVICE ROUTINES (ISRs)
 * ============================================================================== */

// ADC Interrupt Handler: Automatically triggered when conversion completes
void ADC_IRQHandler(void) {
    if (ADC1->SR & (1 << 1)) {           // Check EOC flag
        adcVal = ADC1->DR;               // Reading DR automatically clears EOC flag
    }
}

// EXTI0 Interrupt Handler: Triggered when PA0 button is pressed
void EXTI0_IRQHandler(void) {
    if (EXTI->PR & (1 << 0)) {           // Check pending flag
        EXTI->PR = (1 << 0);             // Clear flag by writing 1

        manualMode = !manualMode;        // Toggle AUTO <-> MANUAL mode
    }
}

// SysTick Interrupt Handler: Runs every 1 ms
void SysTick_Handler(void) {
    static uint16_t blinkCounter = 0;
    msTicks++;

    if (manualMode) {
        // MANUAL MODE: Always keep LED ON
        GPIOC->ODR |= (1 << 13);
        ledState = 1;                    // ON
        blinkCounter = 0;
    } else {
        // AUTO MODE: Control LED based on ADC value
        if (adcVal < DARK_THRESHOLD) {
            // Dark: Blink LED every 250 ms (2 Hz)
            blinkCounter++;
            if (blinkCounter >= 250) {
                blinkCounter = 0;
                GPIOC->ODR ^= (1 << 13); // Toggle LED
            }
            ledState = 2;                // BLINKING
        } else {
            // Bright: Turn LED OFF
            GPIOC->ODR &= ~(1 << 13);
            ledState = 0;                // OFF
            blinkCounter = 0;
        }
    }
}

/* ==============================================================================
 * SECTION 4: MAIN PROGRAM
 * ============================================================================== */
int main(void) {
    char line0[17];
    char line1[17];

    // Initialize given LCD/I2C
    I2C1_Init();
    LCD_Init();

    // Initialize our hardware & interrupts
    GPIO_Init();
    EXTI0_Init();
    SysTick_Init();
    ADC1_Init();

    LCD_SendCmd(0x01); // Clear LCD
    delay_ms(5);

    while (1) {
        // Read current state atomically
        uint16_t currentAdc = adcVal;
        uint8_t  currentMode = manualMode;
        uint8_t  currentLed  = ledState;

        // Format Line 0: "ADC: 1850 [DARK]"
        snprintf(line0, sizeof(line0), "ADC:%-4u [%s]",
                 currentAdc,
                 (currentAdc < DARK_THRESHOLD) ? "DARK" : "BRT ");

        // Format Line 1: "MODE:AUTO L:BLK "
        snprintf(line1, sizeof(line1), "MOD:%s L:%s",
                 currentMode ? "MAN " : "AUTO",
                 (currentLed == 2) ? "BLK" : (currentLed == 1 ? "ON " : "OFF"));

        // Update LCD lines
        LCD_SetCursor(0, 0);
        LCD_Print(line0);

        LCD_SetCursor(1, 0);
        LCD_Print(line1);

        delay_ms(300); // Non-critical LCD refresh delay in main loop
    }
}

