#include "stm32f4xx.h"
#include <stdio.h>
volatile unsigned int adcval = 0;
void delay_ms(uint32_t ms) {
    for (uint32_t i = 0; i < ms * 8000; i++){
      __NOP();
    }
}
void i2c(uint8_t d)                                 // 1 byte to PCF8574 (39<<1)
{
    while (I2C1->SR2 & 2);
    I2C1->CR1 |= 1 << 8;
    while (!(I2C1->SR1 & 1));
    I2C1->DR = 78;                                  // 126 if PCF8574A (0x3F)
    while (!(I2C1->SR1 & 2));
    (void)I2C1->SR2;
    I2C1->DR = d;
    while (!(I2C1->SR1 & 4));
    I2C1->CR1 |= 1 << 9;
}
void lcd(uint8_t v, uint8_t rs)                     // rs=0 cmd, rs=1 data
{
    uint8_t n[2] = { v & 240, v << 4 };//1)v<<4
    for (int i = 0; i < 2; i++) {
        i2c(n[i] | 12 | rs);
        delay_ms(1);
        i2c(n[i] | 8 | rs);
    }
}
void print(char *s) {
    while (*s){
     lcd(*s++, 1);
    }
}
void ADC_IRQHandler(void)
{
    adcval = ADC1->DR;
    if(adcval < 512)
    {
        SysTick->CTRL |= (1U<<0);//2)SysTick->CTRL
    }
    else
    {
        SysTick->CTRL &= ~(1U<<0);
        GPIOC->ODR |= (1U<<13);
    }
}
void SysTick_Handler(void)
{
    GPIOC->ODR ^= (1U<<13);
}

int main(void)
{
    RCC->AHB1ENR |= (1U<<0);                        // clock for GPIOA
    RCC->AHB1ENR |= (1U<<1);                        // clock for GPIOB
    RCC->AHB1ENR |= (1U<<2);                   // clock for GPIOC
    RCC->APB2ENR |= (1U<<8);//3.1)(1U<<8)                      // clock for ADC1
    GPIOA->MODER |= (3U<<0);                        // PA0 analog mode
    GPIOC->MODER &= ~(3U<<26);                      // clear PC13 mode bits
    GPIOC->MODER |= (1U<<26);                       // PC13 output mode

    ADC1->CR1 &= ~(3U<<24);                         // clear resolution bits
    ADC1->CR1 |= (1U<<24);                          // 10-bit resolution
    ADC1->SMPR2 |= (7U<<0);//3.2)SMPR2 |= (7U<<0)                         // longest sampling time
    ADC1->SQR3 = 0;                                 // first conversion: channel 0
    ADC1->CR1 |= (1U<<5);                           // enable EOC interrupt
    ADC1->CR2 |= (1U<<1);                           // continuous conversion mode

    NVIC_EnableIRQ(ADC_IRQn);                       // enable ADC interrupt in NVIC

    SysTick->LOAD = 8000000U-1;                     // 0.5 s at 16 MHz
    SysTick->VAL = 0;                               // clear counter
    SysTick->CTRL = (1U<<1)|(1U<<2);                // interrupt + CPU clock (stopped)
    ADC1->CR2 |= (1U<<0);                           // switch ADC on
    ADC1->CR2 |= (1U<<30);                          // start conversion
    RCC->APB1ENR |= (1U<<21);                       // clock for I2C1
    GPIOB->MODER  |= (2U<<12) | (2U<<14);           // PB6, PB7 alternate function
    GPIOB->OTYPER |= (1U<<6) | (1U<<7);             // open-drain outputs
    GPIOB->PUPDR  |= (1U<<12) | (1U<<14);           // internal pull-ups
    GPIOB->AFR[0] |= (4U<<24) | (4U<<28);           // AF4 = I2C1
    I2C1->CR1 |= (1U<<15);                          // reset I2C1 (clears stuck BUSY)
    I2C1->CR1 &= ~(1U<<15);
    I2C1->CR2 = 16; I2C1->CCR = 80; I2C1->TRISE = 17;   // 16 MHz, 100 kHz timing
    I2C1->CR1 |= 1;                                 // enable I2C1

    uint8_t init[] = { 51, 50, 40, 12, 1 };         // LCD init commands
    delay_ms(50);                                   // LCD power-up wait
    for (int i = 0; i < 5; i++) { lcd(init[i], 0); delay_ms(5); }   // 5 ms after each init command
    lcd(128, 0); print("POT Value:");               // title on row 1
    while(1)                                        // loop forever
    {
        char buf[8];                                // text buffer for number
        unsigned int v = adcval;                    // copy latest value
        lcd(192, 0);                                // cursor to row 2
        sprintf(buf, "%4u", v);//4)buf                    // number to padded text
        print(buf);                                 // show on LCD
        delay_ms(500);                              // refresh every 0.5 s
    }
}