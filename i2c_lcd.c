/* ── Configuration bits ─────────────────────────────────────── */
#pragma config FOSC  = HS       /* High-Speed crystal 12 MHz     */
#pragma config WDTE  = OFF      /* Watchdog Timer disabled       */
#pragma config PWRTE = ON       /* Power-up Timer enabled        */
#pragma config BOREN = ON       /* Brown-out Reset enabled       */
#pragma config LVP   = OFF      /* Low-Voltage Programming off   */
#pragma config CPD   = OFF      /* Data EEPROM protection off    */
#pragma config WRT   = OFF      /* Flash write protection off    */
#pragma config CP    = OFF      /* Code protection off           */

#include <xc.h>
#include <stdint.h>

/* ── Constants ──────────────────────────────────────────────── */
#define _XTAL_FREQ      12000000UL

#define LCD_I2C_ADDR    0x27        /* PCF8574 address (0x3F for PCF8574A) */
#define I2C_BAUD        100000UL    /* 100 kHz                             */

/* PCF8574 control bits */
#define LCD_RS          0x01        /* P0 */
#define LCD_RW          0x02        /* P1 */
#define LCD_EN          0x04        /* P2 */
#define LCD_BL          0x08        /* P3 — backlight ON */

/* HD44780 commands */
#define LCD_CLEAR       0x01
#define LCD_HOME        0x02
#define LCD_ENTRY_MODE  0x06
#define LCD_DISPLAY_ON  0x0C
#define LCD_FUNCTION_4B 0x28        /* 4-bit, 2-line, 5×8 */
#define LCD_SET_DDRAM   0x80

/* Row DDRAM offsets */
#define LCD_ROW0        0x00
#define LCD_ROW1        0x40

/* ── ACK LED ─────────────────────────────────────────────────── */
#define ACK_LED         RB4  /* LED on RB4: ON = ACK received */
#define ACK_LED_TRIS    TRISBbits.TRISB4

/* ── I2C ─────────────────────────────────────────────────────── */
static void I2C_Init(void)
{
    TRISB &= ~(1<<4);
    TRISCbits.TRISC3 = 1;           /* SCL — input (MSSP controls it) */
    TRISCbits.TRISC4 = 1;           /* SDA */
    SSPCON  = 0x28;                 /* I2C master mode, SSPEN = 1     */
    SSPCON2 = 0x00;
    SSPADD  = (uint8_t)((_XTAL_FREQ / (4UL * I2C_BAUD)) - 1); /* 29 @ 12 MHz / 100 kHz */
    SSPSTAT = 0x00;
}

static void I2C_Start(void)
{
    SSPCON2bits.SEN = 1;
    while (SSPCON2bits.SEN);
}

static void I2C_Stop(void)
{
    SSPCON2bits.PEN = 1;
    while (SSPCON2bits.PEN);
}

/* Returns 1 if ACK received, 0 if NACK */
static uint8_t I2C_Write(uint8_t data)
{
    SSPBUF = data;
    while (SSPSTATbits.BF);         /* wait until buffer is empty */
    __delay_us(10);
    
    if (SSPCON2bits.ACKSTAT) {      /* ACKSTAT=1 means NACK       */
        ACK_LED = 0;
        return 0;
    }
    ACK_LED = 1;                    /* ACK received — LED on RB4  */
    return 1;
}

static void PCF8574_Write(uint8_t data)
{
    I2C_Start();
    I2C_Write((uint8_t)(LCD_I2C_ADDR << 1));  /* address + write */
    I2C_Write(data);
    I2C_Stop();
}

/* ── LCD low-level ───────────────────────────────────────────── */
static void LCD_Pulse(uint8_t nibble)
{
    PCF8574_Write(nibble | LCD_EN);   /* EN high — latch data */
    __delay_us(2);                    /* >1 µs — wider pulse for 12 MHz */
    PCF8574_Write(nibble & ~LCD_EN);  /* EN low               */
    __delay_us(60);                   /* >37 µs execution time */
}

/* Send one full byte as two 4-bit nibbles.
   rs = LCD_RS for character data, 0 for commands. */
void LCD_Send(uint8_t value, uint8_t rs)
{
    uint8_t hi = (value & 0xF0)         | LCD_BL | rs;
    uint8_t lo = ((value << 4) & 0xF0) | LCD_BL | rs;
    LCD_Pulse(hi);
    LCD_Pulse(lo);
}

/* ── LCD public API ──────────────────────────────────────────── */
void LCD_Command(uint8_t cmd)
{
    LCD_Send(cmd, 0);
    if (cmd < 0x04) __delay_ms(2);  /* Clear / Home need longer */
}

void LCD_Char(char c)
{
    LCD_Send((uint8_t)c, LCD_RS);
}

 void LCD_String(const char *s)
{
    while (*s) LCD_Char(*s++);
}

void LCD_SetCursor(uint8_t row, uint8_t col)
{
    const uint8_t offsets[] = {LCD_ROW0, LCD_ROW1};
    LCD_Command((uint8_t)(LCD_SET_DDRAM | (offsets[row & 1] + col)));
}

/* HD44780 4-bit initialisation (per datasheet Figure 24) */
void LCD_Init(void)
{
    I2C_Init();
    __delay_ms(50);                     /* power-on delay */

    /* Three "wake-up" pulses in 8-bit mode */
    PCF8574_Write(0x30 | LCD_BL | LCD_EN); __delay_us(1);
    PCF8574_Write(0x30 | LCD_BL);          __delay_ms(5);

    PCF8574_Write(0x30 | LCD_BL | LCD_EN); __delay_us(1);
    PCF8574_Write(0x30 | LCD_BL);          __delay_us(200);

    PCF8574_Write(0x30 | LCD_BL | LCD_EN); __delay_us(1);
    PCF8574_Write(0x30 | LCD_BL);          __delay_us(200);

    /* Switch to 4-bit mode */
    PCF8574_Write(0x20 | LCD_BL | LCD_EN); __delay_us(1);
    PCF8574_Write(0x20 | LCD_BL);          __delay_us(200);

    /* Configure the display */
    LCD_Command(LCD_FUNCTION_4B);       /* 2-line, 5×8 font  */
    LCD_Command(LCD_DISPLAY_ON);        /* display on         */
    LCD_Command(LCD_CLEAR);             /* clear screen       */
    LCD_Command(LCD_ENTRY_MODE);        /* cursor moves right */
}
