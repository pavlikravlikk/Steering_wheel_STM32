FW   = ../../steeringwheel_firmware
CC   = arm-none-eabi-gcc
CPU  = -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
INC  = -I$(FW)/Drivers/CMSIS/Include -I$(FW)/Drivers/CMSIS/Device/ST/STM32F3xx/Include
CFLAGS  = $(CPU) -DSTM32F303xC $(INC) -Os -g -Wall
LDFLAGS = $(CPU) -T STM32F303xx_FLASH.ld --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections

hall_led.elf: main.c startup_stm32f303xc.s
	$(CC) $(CFLAGS) $(LDFLAGS) $^ -o $@
	arm-none-eabi-size $@

flash: hall_led.elf
	openocd -f board/stm32f3discovery.cfg -c "program hall_led.elf verify reset exit"

# Live sensor values in a loop (Ctrl+C to stop).
watch: hall_led.elf
	./live.sh

clean:
	rm -f hall_led.elf
