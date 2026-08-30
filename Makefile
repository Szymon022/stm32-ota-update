BOOTLOADER_DIR = ./bootloader/bootloader
APP_DIR = ./app/app
LIBS_DIR = ./libs
SHARED_DIR = ./shared

.PHONY: bootloader tests shared_tests bootloader_tests

bootloader:
	make -C $(BOOTLOADER_DIR) -f STM32Make.make

tests:  bootloader_tests shared_tests

shared_tests:
	make -C $(SHARED_DIR)/tests

bootloader_tests:
	make -C $(BOOTLOADER_DIR)/tests


