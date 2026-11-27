
#include "stm32f4xx.h"
#include <stdio.h>
#include <stdint.h>

#define PCF8574_ADDR  0x4E

#define LED1          (1U << 9)   // PB9
#define LED2          (1U << 13)  // PC13

#define ADC_THRESHOLD 2048U

// Variables shared between main and interrupt handlers
volatile uint16_t adcValue = 0;
volatile uint8_t led1State = 0;
volatile uint8_t blinkEnabled = 0;
volatile uint32_t millis = 0;


// ==================================================
// 1. SOFTWARE DELAY
// ==================================================

void delay_ms(uint32_t ms)
{
    for(uint32_t i = 0; i < ms * 8000U; i++)
    {
        __NOP();
    }
}


// ==================================================
// 2. I2C INITIALIZATION
// PB6 = SCL, PB7 = SDA
// ==================================================

void I2C1_Init(void)
{
    RCC->AHB1ENR |= (1U << 1);    // Enable GPIOB clock
    RCC->APB1ENR |= (1U << 21);   // Enable I2C1 clock

    // Configure PB6 and PB7 as alternate function
    GPIOB->MODER &= ~((3U << 12) | (3U << 14));
    GPIOB->MODER |=  ((2U << 12) | (2U << 14));

    // Open-drain configuration
    GPIOB->OTYPER |= (1U << 6) | (1U << 7);

    // High speed
    GPIOB->OSPEEDR |= (3U << 12) | (3U << 14);

    // Pull-up
    GPIOB->PUPDR &= ~((3U << 12) | (3U << 14));
    GPIOB->PUPDR |=  ((1U << 12) | (1U << 14));

    // AF4 = I2C1
    GPIOB->AFR[0] &= ~((15U << 24) | (15U << 28));
    GPIOB->AFR[0] |=  ((4U << 24) | (4U << 28));

    // Reset I2C1
    I2C1->CR1 |= (1U << 15);
    I2C1->CR1 &= ~(1U << 15);

    // I2C timing: PCLK1 = 16 MHz, 100 kHz
    I2C1->CR2 = 16;
    I2C1->CCR = 80;
    I2C1->TRISE = 17;

    // Enable I2C1
    I2C1->CR1 |= (1U << 0);
}


// ==================================================
// 3. I2C WRITE FUNCTION
// ==================================================

void I2C1_Write(uint8_t addr, uint8_t data)
{
    while(I2C1->SR2 & (1U << 1));  // Wait until BUSY clears

    I2C1->CR1 |= (1U << 8);        // START

    while(!(I2C1->SR1 & (1U << 0))); // Wait SB

    I2C1->DR = addr;               // Send slave address

    while(!(I2C1->SR1 & (1U << 1))); // Wait ADDR

    (void)I2C1->SR2;               // Clear ADDR

    while(!(I2C1->SR1 & (1U << 7))); // Wait TXE

    I2C1->DR = data;               // Send data

    while(!(I2C1->SR1 & (1U << 2))); // Wait BTF

    I2C1->CR1 |= (1U << 9);        // STOP
}


// ==================================================
// 4. LCD COMMAND FUNCTION
// ==================================================

void LCD_SendCmd(uint8_t cmd)
{
    uint8_t high = cmd & 0xF0;
    uint8_t low  = (cmd << 4) & 0xF0;

    // Send higher nibble
    I2C1_Write(PCF8574_ADDR, high | 0x0C);
    delay_ms(1);
    I2C1_Write(PCF8574_ADDR, high | 0x08);

    // Send lower nibble
    I2C1_Write(PCF8574_ADDR, low | 0x0C);
    delay_ms(1);
    I2C1_Write(PCF8574_ADDR, low | 0x08);
}


// ==================================================
// 5. LCD DATA FUNCTION
// ==================================================

void LCD_SendData(uint8_t data)
{
    uint8_t high = data & 0xF0;
    uint8_t low  = (data << 4) & 0xF0;

    // Send higher nibble
    I2C1_Write(PCF8574_ADDR, high | 0x0D);
    delay_ms(1);
    I2C1_Write(PCF8574_ADDR, high | 0x09);

    // Send lower nibble
    I2C1_Write(PCF8574_ADDR, low | 0x0D);
    delay_ms(1);
    I2C1_Write(PCF8574_ADDR, low | 0x09);
}


// ==================================================
// 6. LCD INITIALIZATION
// ==================================================

void LCD_Init(void)
{
    delay_ms(50);

    LCD_SendCmd(0x33);  // Initialization
    LCD_SendCmd(0x32);  // 4-bit mode
    LCD_SendCmd(0x28);  // 2 lines, 5x8 font
    LCD_SendCmd(0x0C);  // Display ON, cursor OFF
    LCD_SendCmd(0x06);  // Entry mode
    LCD_SendCmd(0x01);  // Clear display

    delay_ms(5);
}


// ==================================================
// 7. LCD CURSOR POSITION
// ==================================================

void LCD_SetCursor(uint8_t row, uint8_t col)
{
    uint8_t addr = (row == 0 ? 0x80 : 0xC0) + col;

    LCD_SendCmd(addr);
}


// ==================================================
// 8. LCD PRINT STRING
// ==================================================

void LCD_Print(const char *str)
{
    while(*str)
    {
        LCD_SendData(*str++);
    }
}


// Print exactly 16 characters to prevent old characters
void LCD_PrintLine(uint8_t row, const char *str)
{
    LCD_SetCursor(row, 0);

    for(int i = 0; i < 16; i++)
    {
        if(*str)
            LCD_SendData(*str++);
        else
            LCD_SendData(' ');
    }
}


// ==================================================
// 9. GPIO INITIALIZATION
// ==================================================

void GPIO_Init(void)
{
    RCC->AHB1ENR |= (1U << 0);  // GPIOA clock
    RCC->AHB1ENR |= (1U << 1);  // GPIOB clock
    RCC->AHB1ENR |= (1U << 2);  // GPIOC clock

    // PA0 = Input (Button 1)
    GPIOA->MODER &= ~(3U << 0);

    // PA0 pull-up
    GPIOA->PUPDR &= ~(3U << 0);
    GPIOA->PUPDR |=  (1U << 0);

    // PA1 = Analog (ADC channel 1)
    GPIOA->MODER &= ~(3U << 2);
    GPIOA->MODER |=  (3U << 2);

    GPIOA->PUPDR &= ~(3U << 2);

    // PB9 = Output (LED 1)
    GPIOB->MODER &= ~(3U << 18);
    GPIOB->MODER |=  (1U << 18);

    // PB10 = Input (Button 2)
    GPIOB->MODER &= ~(3U << 20);

    // PB10 pull-up
    GPIOB->PUPDR &= ~(3U << 20);
    GPIOB->PUPDR |=  (1U << 20);

    // PC13 = Output (LED 2)
    GPIOC->MODER &= ~(3U << 26);
    GPIOC->MODER |=  (1U << 26);

    // Initially both LEDs OFF
    GPIOB->BSRR = LED1 << 16;
    GPIOC->BSRR = LED2 << 16;
}


// ==================================================
// 10. EXTI INITIALIZATION
// PA0  = EXTI0
// PB10 = EXTI10
// ==================================================

void EXTI_Init(void)
{
    // Enable SYSCFG clock
    RCC->APB2ENR |= (1U << 14);

    // PA0 -> EXTI0
    SYSCFG->EXTICR[0] &= ~(15U << 0);

    // PB10 -> EXTI10
    SYSCFG->EXTICR[2] &= ~(15U << 8);
    SYSCFG->EXTICR[2] |=  (1U << 8);

    // Unmask EXTI0 and EXTI10
    EXTI->IMR |= (1U << 0);
    EXTI->IMR |= (1U << 10);

    // Disable rising edge
    EXTI->RTSR &= ~((1U << 0) | (1U << 10));

    // Enable falling edge
    EXTI->FTSR |= (1U << 0);
    EXTI->FTSR |= (1U << 10);

    // Clear pending flags
    EXTI->PR = (1U << 0) | (1U << 10);

    // Enable NVIC
    NVIC_EnableIRQ(EXTI0_IRQn);
    NVIC_EnableIRQ(EXTI15_10_IRQn);
}


// ==================================================
// 11. ADC INITIALIZATION
// PA1 = ADC1 CHANNEL 1
// 12-bit resolution
// Continuous conversion + EOC interrupt
// ==================================================

void ADC1_Init(void)
{
    RCC->APB2ENR |= (1U << 8);  // Enable ADC1 clock

    // ADC prescaler = PCLK2 / 2
    ADC->CCR &= ~(3U << 16);

    // Reset ADC registers
    ADC1->CR1 = 0;
    ADC1->CR2 = 0;

    // Enable EOC interrupt
    ADC1->CR1 |= (1U << 5);

    // Sampling time = 480 cycles for channel 1
    ADC1->SMPR2 &= ~(7U << 3);
    ADC1->SMPR2 |=  (7U << 3);

    // Select ADC channel 1
    ADC1->SQR3 = 1;

    // Sequence length = 1
    ADC1->SQR1 = 0;

    // Continuous conversion
    ADC1->CR2 |= (1U << 1);

    // Enable ADC interrupt in NVIC
    NVIC_EnableIRQ(ADC_IRQn);

    // Enable ADC
    ADC1->CR2 |= (1U << 0);

    // Start conversion
    ADC1->CR2 |= (1U << 30);
}


// ==================================================
// 12. SYSTICK INITIALIZATION
// HCLK = 16 MHz
// Interrupt every 1 ms
// ==================================================

void SysTick_Init(void)
{
    SysTick->CTRL = 0;

    // 16 MHz / 1000 Hz = 16000 cycles
    SysTick->LOAD = 16000U - 1U;

    SysTick->VAL = 0;

    // Processor clock
    SysTick->CTRL |= (1U << 2);

    // Enable SysTick interrupt
    SysTick->CTRL |= (1U << 1);

    // Enable timer
    SysTick->CTRL |= (1U << 0);
}


// ==================================================
// 13. ADC INTERRUPT HANDLER
// Executes after ADC conversion completes
// ==================================================

void ADC_IRQHandler(void)
{
    if(ADC1->SR & (1U << 1))
    {
        // Read ADC result
        // Reading DR clears EOC
        adcValue = ADC1->DR;
    }
}


// ==================================================
// 14. EXTI0 INTERRUPT HANDLER
// PA0 button -> Toggle PB9 LED
// ==================================================

void EXTI0_IRQHandler(void)
{
    if(EXTI->PR & (1U << 0))
    {
        // Clear pending flag
        EXTI->PR = (1U << 0);

        // Toggle LED state
        led1State = !led1State;

        if(led1State)
            GPIOB->BSRR = LED1;          // LED ON
        else
            GPIOB->BSRR = LED1 << 16;    // LED OFF
    }
}


// ==================================================
// 15. EXTI15_10 INTERRUPT HANDLER
// PB10 button -> Enable/Disable blinking
// ==================================================

void EXTI15_10_IRQHandler(void)
{
    if(EXTI->PR & (1U << 10))
    {
        // Clear pending flag
        EXTI->PR = (1U << 10);

        // Toggle blinking permission
        blinkEnabled = !blinkEnabled;

        // Turn LED OFF when blinking is disabled
        if(!blinkEnabled)
            GPIOC->BSRR = LED2 << 16;
    }
}


// ==================================================
// 16. SYSTICK INTERRUPT HANDLER
// Executes every 1 ms
// ==================================================

void SysTick_Handler(void)
{
    static uint16_t counter = 0;

    millis++;

    counter++;

    // 500 ms elapsed
    if(counter >= 500)
    {
        counter = 0;

        // Blink only when enabled and ADC > 2048
        if(blinkEnabled && adcValue > ADC_THRESHOLD)
        {
            GPIOC->ODR ^= LED2;
        }
        else
        {
            // Turn LED OFF
            GPIOC->BSRR = LED2 << 16;
        }
    }
}


// ==================================================
// 17. MAIN FUNCTION
// ==================================================

int main(void)
{
    char line1[17];
    char line2[17];

    // Initialize peripherals
    GPIO_Init();

    I2C1_Init();

    LCD_Init();

    EXTI_Init();

    SysTick_Init();

    ADC1_Init();

    while(1)
    {
        // Copy interrupt-updated variables
        // Each individual aligned read is atomic on Cortex-M4
        uint16_t value = adcValue;
        uint8_t ledState = led1State;
        uint8_t blinkState = blinkEnabled;

        // Prepare LCD row 1
        snprintf(line1, sizeof(line1),
                 "ADC: %4u",
                 (unsigned int)value);

        // Prepare LCD row 2
        snprintf(line2, sizeof(line2),
                 "PB9:%s BLK:%s",
                 ledState ? "ON" : "OFF",
                 blinkState ? "ON" : "OFF");

        // Display values
        LCD_PrintLine(0, line1);

        LCD_PrintLine(1, line2);

        delay_ms(200);
    }
}
