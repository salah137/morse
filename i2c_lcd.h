#ifndef I2C_LCD_H
#define I2C_LCD_H
#include "stdint.h"

void LCD_Init(void);
void LCD_SetCursor(uint8_t row, uint8_t col);
void LCD_String(const char *s);
void LCD_Char(char c);
void LCD_Command(uint8_t cmd);

#endif