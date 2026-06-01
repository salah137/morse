MCU = 16F877A
CC = xc8-cc
TARGET = main
SRC =  main.c i2c_lcd.c
PORT = /dev/ttyUSB0
PIC = 16F877A


CFLAGS = -mcpu=$(MCU) -O1 -std=c99 -WALL -Wl --memorysummary -mdfp="/home/salah/dfp/PIC16Fxxx_DFP/xc8"
         
all:  $(TARGET).hex $(BOOLA).hex

$(TARGET).hex: $(SRC)
	$(CC) $(CFLAGS) -o $(TARGET).hex $(SRC) 

clean:
	rm -f *.hex *.map *.sym *.cmf *.d *.p1 *.pre

flash: $(TARGET).hex
	picpro program -p ${PORT} -i $(TARGET).hex -t $(PIC) 

.PHONY: all clean flash
