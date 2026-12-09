BOOTLOADER_DIR = ./bootloader/bootloader
APP_DIR = ./app/app
LIBS_DIR = ./libs
SHARED_DIR = ./shared

.PHONY: clean flash bootloader app app_bank0 app_bank1 flash_bootloader flash_app0 tests shared_tests bootloader_tests compiledb

bootloader:
	$(MAKE) -C $(BOOTLOADER_DIR) -f STM32Make.make

app: app_bank0 app_bank1

app_bank0:
	$(MAKE) -C $(APP_DIR) -f STM32Make.make TARGET=app_bank0 FLASH_ORIGIN=0x08010000

app_bank1:
	$(MAKE) -C $(APP_DIR) -f STM32Make.make TARGET=app_bank1 FLASH_ORIGIN=0x08040000

flash_bootloader:
	$(MAKE) -C $(BOOTLOADER_DIR) -f STM32Make.make flash

flash_app0:
	$(MAKE) -C $(APP_DIR) -f STM32Make.make TARGET=app_bank0 FLASH_ORIGIN=0x08010000 flash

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
	# bear --append -- make app
	# bear --append -- make tests


