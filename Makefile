BOOTLOADER_DIR = ./bootloader/bootloader
APP_DIR = ./app/app
LIBS_DIR = ./libs
SHARED_DIR = ./shared

.PHONY: clean flash bootloader app tests shared_tests bootloader_tests compiledb

bootloader:
	make -C $(BOOTLOADER_DIR) -f STM32Make.make

app:
	make -C $(APP_DIR) -f STM32Make.make

flash_bootloader:
	make -C $(BOOTLOADER_DIR) -f STM32Make.make flash

tests: bootloader_tests shared_tests

shared_tests:
	make -C $(SHARED_DIR)/tests

bootloader_tests:
	make -C $(BOOTLOADER_DIR)/tests unit_tests

clean:
	rm -rf compile_commands.json
	make -C $(BOOTLOADER_DIR) -f STM32Make.make clean
	make -C $(BOOTLOADER_DIR)/tests clean
	make -C $(APP_DIR) -f STM32Make.make clean
	make -C $(SHARED_DIR)/tests clean

compiledb: clean
	bear -- make bootloader
	bear --append -- make app
	bear --append -- make tests


