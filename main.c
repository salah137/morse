#include "i2c_lcd.h"
#include <stdint.h>
#include <string.h>
#include <xc.h>

// --- Configuration Bits ---
#pragma config FOSC = HS  // High-Speed Crystal Oscillator
#pragma config WDTE = OFF // Watchdog Timer Disabled
#pragma config PWRTE = ON // Power-up Timer Enabled
#pragma config BOREN = ON // Brown-out Reset Enabled
#pragma config LVP = OFF  // Low-Voltage Programming Disabled
#pragma config CPD = OFF  // Data EEPROM Memory Code Protection Disabled
#pragma config WRT = OFF  // Flash Program Memory Write Enable Disabled
#pragma config CP = OFF   // Flash Program Memory Code Protection Disabled

// --- System Clock & Timing ---
#define _XTAL_FREQ 12000000 
#define TIMER0_RELOAD 61 
#define MORSE_MAX_LEN 5

// Timing thresholds in centiseconds (1 cs = 10 ms)
#define DOT_DASH_THRESHOLD 30
#define LETTER_GAP 60
#define DEBOUNCE_DELAY 3

// --- Morse Code Structures ---
typedef struct {
  const char *morse_pattern;
  char character;
} morse_map_t;

// Complete dictionary map for clean lookups without positional math errors
static const morse_map_t morse_dict[] = {
    {".-", 'A'},   {"-...", 'B'}, {"-.-.", 'C'}, {"-..", 'D'},  {".", 'E'},
    {"..-.", 'F'}, {"--.", 'G'},  {"....", 'H'}, {"..", 'I'},   {".---", 'J'},
    {"-.-", 'K'},  {".-..", 'L'}, {"--", 'M'},   {"-.", 'N'},   {"---", 'O'},
    {".--.", 'P'}, {"--.-", 'Q'}, {".-.", 'R'},  {"...", 'S'},  {"-", 'T'},
    {"..-", 'U'},  {"...-", 'V'}, {".--", 'W'},  {"-..-", 'X'}, {"-.--", 'Y'},
    {"--..", 'Z'}

};
#define DICT_SIZE (sizeof(morse_dict) / sizeof(morse_dict[0]))

// --- Global Buffers & Variables ---
char word_morse[MORSE_MAX_LEN + 1];
volatile uint8_t morse_pin = 0;

volatile uint8_t cs_ticks = 0;
volatile uint8_t timer_tick = 0;
volatile uint8_t button_pressed_cs = 0;
volatile uint8_t button_released_cs = 0;
volatile uint8_t waiting_for_release = 0;
volatile uint8_t button_event = 0;
volatile uint8_t last_interrupt_cs = 0;

static uint8_t lookup_morse(const char *pattern) {
  for (uint8_t i = 0; i < DICT_SIZE; i++) {

    if (strcmp(morse_dict[i].morse_pattern, pattern) == 0) {
      return i;
    }
  }
  return -1; 
}

// --- Interrupt Service Routine ---
void __interrupt() morse_isr(void) {
  // 1. System Centisecond Tick Engine
  if (T0IF && T0IE) {
    TMR0 = TIMER0_RELOAD;
    T0IF = 0;
    timer_tick++;
    if (timer_tick >= 10) { // 10 * 1ms = 10ms (1 Centisecond)
      timer_tick = 0;
      cs_ticks++;
    }
  }

  // 2. Button Edge State Machine (RB0/INT)
  if (INTF && INTE) {
    INTF = 0;

    // Software Debounce Filter
    if ((uint8_t)(cs_ticks - last_interrupt_cs) < DEBOUNCE_DELAY) {
      return;
    }
    last_interrupt_cs = cs_ticks;

    if (!waiting_for_release) {
      // Button Pressed (Falling edge to GND)
      button_pressed_cs = cs_ticks;
      waiting_for_release = 1;
      INTEDG = 1; // Swap edge trigger to catch release
      RB4 = 1;    // Turn on indicator LED
    } else {
      // Button Released (Rising edge to VCC via Pull-up)
      button_released_cs = cs_ticks;
      waiting_for_release = 0;
      INTEDG = 0;       // Swap edge trigger to catch next press
      RB4 = 0;          // Turn off indicator LED
      button_event = 1; // Alert main thread
    }
  }
}

// --- Peripherals Initialization ---
void setup_hardware(void) {

  OPTION_REG &= ~(1 << 5); 
  OPTION_REG &= ~(1 << 3); 
  OPTION_REG &= ~0x07;
  OPTION_REG |= 0x03; 
  TMR0 = TIMER0_RELOAD;

  // Port Configuration
  OPTION_REG &= ~(1 << 7); 
  TRISB = 0x01;            // RB0/INT 
  TRISA = 0x00;
  TRISD = 0x00; 
  TRISE = 0x00;
  ADCON1 = 0x06; 

  PORTB = 0x00;
  PORTD = 0x00;

  INTEDG = 0;
  T0IE = 1;
  INTE = 1;
  GIE = 1;
}

// --- Main Program Workflow ---
void main(void) {
  setup_hardware();
  LCD_Init(); // Uses your preexisting i2c_lcd function configuration

  word_morse[0] = '\0';
  uint8_t col = 0;
  uint8_t row = 0;

  PORTD = 0;
  PORTA = 0;
  
  while (1) {
    // Shared Atomic Local Snapshot Copies
    uint8_t current_cs;
    uint8_t is_waiting;
    uint8_t released_at;

    GIE = 0; // Temporarily pause interrupts
    current_cs = cs_ticks;
    is_waiting = waiting_for_release;
    released_at = button_released_cs;
    GIE = 1; // Restore interrupts

    // Action A: Process a finished button release event
    if (button_event) {
        PORTD = 0;
        PORTA = 0;

      button_event = 0;

      if (morse_pin < MORSE_MAX_LEN) {
        uint8_t hold_duration = (uint8_t)(released_at - button_pressed_cs);

        // Assign dot or dash based on hold length
        word_morse[morse_pin] =
            (hold_duration >= DOT_DASH_THRESHOLD) ? '-' : '.';
        morse_pin++;
        word_morse[morse_pin] = '\0';

        uint8_t current_char = lookup_morse(word_morse);

        if (current_char != -1) {
          PORTD |= (1 << (current_char % 8));
          PORTA &= ~(1 << current_char / 8);

        }
      }
    }

    // Action B: Identify letter gaps (When silent long enough)
    if (!is_waiting && morse_pin > 0) {
      uint8_t silence_duration = (uint8_t)(current_cs - released_at);

      if (silence_duration >= LETTER_GAP) {
        // Perform structural dictionary character parsing
        uint8_t final_char = lookup_morse(word_morse);

        // Print out the decoded value
        LCD_SetCursor(row, col);
        LCD_Char(morse_dict[final_char].character);

        // Advance one space to the right
        col++;

        // Normal sequential text line wrapping logic
        if (col >= 16) {
          col = 0; // Reset back to the first column

          if (row == 0) {
            row = 1; // Finished Row 0, jump to Row 1 safely
          } else {
            // BOTH ROWS FULL: Clean up screen and start completely fresh
            LCD_Command(
                0x01); // Standard HD44780 clear screen command (check if your
                       // i2c_lcd has a custom LCD_Clear() instead!)
            __delay_ms(
                2);  // Clearing the LCD screen takes a bit of hardware time
            row = 0; // Reset to the very beginning
          }
        }

        // Clear sequence parameters to process upcoming patterns
        morse_pin = 0;
        word_morse[0] = '\0';
        PORTD = 0x00;
      }
    }
  }
}
