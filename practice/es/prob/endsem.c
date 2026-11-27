#include "stm32f4xx.h"
#include <stdio.h>


#define PCF8574_ADDR 0x4E


char message1[20]="led pb9 on";
char message2[20]="led pa on";
char blank[20]="        ";
int flag_pb10=0;
int flag_pa0=0;
void delay_ms(uint32_t ms) {
    for(uint32_t i = 0; i < ms * 8000; i++) {
        __NOP();
    }
}

void I2C1_Init(void) {
    RCC->AHB1ENR |= (1<<1);   // Enable GPIOB clock
    RCC->APB1ENR |= (1<<21);  // Enable I2C1 clock

    // Configure PB6, PB7 as AF4 (I2C1), open-drain, high speed, pull-up
    GPIOB->MODER &= ~((3<<12)|(3<<14));
    GPIOB->MODER |=  ((2<<12)|(2<<14));
    GPIOB->OTYPER |= (1<<6)|(1<<7);
    GPIOB->OSPEEDR |= (3<<12)|(3<<14);
    GPIOB->PUPDR   |= (1<<12)|(1<<14);
    GPIOB->AFR[0]  |= (4<<24) | (4<<28);

    // Reset I2C1
    I2C1->CR1 |= (1<<15);
    I2C1->CR1 &= ~(1<<15);

    // Configure I2C timing for PCLK1 = 16 MHz, Standard Mode (100 kHz)
    I2C1->CR2   = 16;   // APB1 clock = 16 MHz
    I2C1->CCR   = 80;   // 100 kHz SCL
    I2C1->TRISE = 17;   // (1000 ns / 62.5 ns) + 1 = 17

    I2C1->CR1 |= (1<<0); // Enable I2C1
}

void I2C1_Write(uint8_t addr, uint8_t data) {
    while(I2C1->SR2 & (1<<1));     // Wait until bus not busy
    I2C1->CR1 |= (1<<8);           // Generate START
    while(!(I2C1->SR1 & (1<<0)));  // Wait for SB

    I2C1->DR = addr;               // Send address
    while(!(I2C1->SR1 & (1<<1)));  // Wait for ADDR
    (void)I2C1->SR2;               // Clear ADDR flag

    while(!(I2C1->SR1 & (1<<7)));  // Wait TXE
    I2C1->DR = data;               // Send data

    while(!(I2C1->SR1 & (1<<2)));  // Wait BTF
    I2C1->CR1 |= (1<<9);           // Generate STOP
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
    delay_ms(50);       // LCD power-up delay
    LCD_SendCmd(0x33);  // init
    LCD_SendCmd(0x32);  // 4-bit mode
    LCD_SendCmd(0x28);  // 2-line, 5x7 font
    LCD_SendCmd(0x0C);  // display on, cursor off
    LCD_SendCmd(0x06);  // entry mode
    LCD_SendCmd(0x01);  // clear display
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


int main(void){
	
	
	RCC->AHB1ENR |=(1U<<0);
	RCC->AHB1ENR |=(1U<<1);
	RCC->AHB1ENR |=(1U<<2);
	
	
	RCC->APB2ENR |=(1U<<14);
	
	GPIOC->MODER &=~(3U<<26);
	GPIOC->MODER |=(1U<<26);
	
	GPIOC->MODER &=~(3U<<28);
	GPIOC->MODER |=(1U<<28);
	
	GPIOB->MODER &=~(3U<<18);
	GPIOB->MODER |=(1U<<18);
	
	GPIOA->MODER &=~(3U<<0);
	GPIOA->PUPDR &=~(3U<<0);
	GPIOA->PUPDR |=(1U<<0);
	
	GPIOB->MODER &=~(3U<<20);
	GPIOB->PUPDR &=~(3U<<20);
	GPIOB->PUPDR |=(1U<<20);
	
	SYSCFG->EXTICR[0] &=~(15U<<0);
	SYSCFG->EXTICR[0] |=(0U<<0);
	
	
	SYSCFG->EXTICR[2] &=~(15U<<8);
	SYSCFG->EXTICR[2] |=(1U<<8);
	
	
	EXTI->IMR |=(1U<<0);
	EXTI->IMR |=(1U<<10);
	
	EXTI->FTSR |=(1U<<0);
	EXTI->FTSR |=(1U<<10);
	
	NVIC_EnableIRQ(EXTI0_IRQn);
	NVIC_EnableIRQ(EXTI15_10_IRQn);
	
	I2C1_Init();
	LCD_Init();
	LCD_SendCmd(0x01);
	LCD_SetCursor(0, 0);
	 
	while(1){
		
		if (flag_pb10) {
        LCD_SetCursor(0, 0);
        LCD_Print(message2);
    }
		else{
			LCD_SetCursor(0, 0);
      LCD_Print(blank);
		}
    if (flag_pa0) {
        LCD_SetCursor(1, 0);
        LCD_Print(message1);
    }
		else{
			LCD_SetCursor(1, 0);
      LCD_Print(blank);
		}
	}
}

void EXTI15_10_IRQHandler(void){
	
	if ((EXTI->PR) & (1U<<10)){
		
		EXTI->PR =(1U<<10);
		flag_pb10 =! flag_pb10;
		GPIOC->ODR ^=(1U<<13);
		
	}
	
}

void EXTI0_IRQHandler(void){
	  
	if ((EXTI->PR) & (1U<<0)){
		
		EXTI->PR =(1U<<0);
		flag_pa0 =!flag_pa0;
		GPIOB->ODR ^=(1U<<9);
		
	}
	
}