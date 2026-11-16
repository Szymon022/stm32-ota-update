CC_FLAGS = -Wall -fsanitize=undefined,address
CC_DEFINES = -DUNITY_OUTPUT_COLOR
CC = gcc $(CC_FLAGS) $(CC_DEFINES)

LIBS_DIR = ../../../libs
DRIVERS_DIR = ../Drivers
SHARED_DIR = ../../../shared
SRC_DIR = ../Src

INCLUDES = $(LIBS_DIR)/unity \
			$(LIBS_DIR)/fff \
			$(DRIVERS_DIR)/esp32/Inc \
			$(DRIVERS_DIR)/uart/Inc \
			$(DRIVERS_DIR)/CMSIS/Include \
			$(DRIVERS_DIR)/CMSIS/Device/ST/STM32F4xx/Include \
			./mocks \
			$(SHARED_DIR)/datastructures/Inc \
			../Inc \
			../Inc/protocol \
			../Inc/flash \
			../Inc/update

TEST_SOURCES = $(LIBS_DIR)/unity/unity.c 

INCLUDE_FLAGS = $(addprefix -I, $(INCLUDES))

OUTPUT_DIR = ../build/tests


all: clean unit_tests

###### esp32_parsers.c tests #####
ESP32_PARSERS_TEST_SOURCES = ./Drivers/esp32/esp32_parsers_test.c \
						$(DRIVERS_DIR)/esp32/Src/esp32_parsers.c

ESP32_PARSERS_BIN = $(OUTPUT_DIR)/esp32_parsers_test
$(ESP32_PARSERS_BIN): $(ESP32_PARSERS_TEST_SOURCES) $(INCLUDES)
	mkdir -p $(OUTPUT_DIR)
	$(CC) $(INCLUDE_FLAGS) $(TEST_SOURCES) $(ESP32_PARSERS_TEST_SOURCES) -o $@



##### esp32.c tests #####
ESP32_TEST_SOURCES = ./Drivers/esp32/esp32_test.c \
						$(DRIVERS_DIR)/esp32/Src/esp32.c \
						$(DRIVERS_DIR)/esp32/Src/esp32_parsers.c \
						$(SHARED_DIR)/datastructures/Src/circular_buffer.c

ESP32_BIN = $(OUTPUT_DIR)/esp32_test
$(ESP32_BIN): $(ESP32_TEST_SOURCES) $(INCLUDES)
	mkdir -p $(OUTPUT_DIR)
	$(CC) $(INCLUDE_FLAGS) $(TEST_SOURCES) $(ESP32_TEST_SOURCES) -o $@

##### esp32_init.c tests #####
ESP32_INIT_TEST_SOURCES = ./esp32_init_test.c \
						$(SRC_DIR)/esp32_init.c

ESP32_INIT_BIN = $(OUTPUT_DIR)/esp32_init_test
$(ESP32_INIT_BIN): $(ESP32_INIT_TEST_SOURCES) $(INCLUDES)
	mkdir -p $(OUTPUT_DIR)
	$(CC) $(INCLUDE_FLAGS) $(TEST_SOURCES) $(ESP32_INIT_TEST_SOURCES) -o $@

TEST_TARGETS = $(ESP32_PARSERS_BIN) \
				$(ESP32_BIN) \
				$(ESP32_INIT_BIN)

##### packet.c tests #####
PACKET_TEST_SOURCES = ./protocol/packet_test.c \
						$(SRC_DIR)/protocol/crc.c \
						$(SRC_DIR)/protocol/packet.c

PACKET_BIN = $(OUTPUT_DIR)/packet_test
$(PACKET_BIN): $(PACKET_TEST_SOURCES) $(INCLUDES)
	mkdir -p $(OUTPUT_DIR)
	$(CC) $(INCLUDE_FLAGS) $(TEST_SOURCES) $(PACKET_TEST_SOURCES) -o $@

##### crc.c tests #####
CRC_TEST_SOURCES = ./protocol/crc_test.c \
						$(SRC_DIR)/protocol/crc.c

CRC_BIN = $(OUTPUT_DIR)/crc_test
$(CRC_BIN): $(CRC_TEST_SOURCES) $(INCLUDES)
	mkdir -p $(OUTPUT_DIR)
	$(CC) $(INCLUDE_FLAGS) $(TEST_SOURCES) $(CRC_TEST_SOURCES) -o $@

##### socket_client.c tests #####
SOCKET_CLIENT_TEST_SOURCES = ./socket_client_test.c \
						$(SRC_DIR)/socket_client.c 

SOCKET_CLIENT_BIN = $(OUTPUT_DIR)/socket_client_test
$(SOCKET_CLIENT_BIN): $(SOCKET_CLIENT_TEST_SOURCES) $(INCLUDES)
	mkdir -p $(OUTPUT_DIR)
	$(CC) $(INCLUDE_FLAGS) $(TEST_SOURCES) $(SOCKET_CLIENT_TEST_SOURCES) -o $@

##### updater.c tests #####
UPDATER_TEST_SOURCES = ./update/updater_test.c \
					   $(SRC_DIR)/update/updater.c

UPDATER_BIN = $(OUTPUT_DIR)/updater_test
$(UPDATER_BIN): $(UPDATER_TEST_SOURCES) $(INCLUDES)
	mkdir -p $(OUTPUT_DIR)
	$(CC) $(INCLUDE_FLAGS) $(TEST_SOURCES) $(UPDATER_TEST_SOURCES) -o $@

TEST_TARGETS = $(ESP32_PARSERS_BIN) \
			   $(PACKET_BIN) \
			   $(CRC_BIN) \
			   $(ESP32_BIN) \
			   $(ESP32_INIT_BIN) \
			   $(SOCKET_CLIENT_BIN) \
			   $(UPDATER_BIN)

unit_tests: $(TEST_TARGETS)
	@./$(ESP32_PARSERS_BIN)
	@./$(PACKET_BIN)
	@./$(CRC_BIN)
	@./$(ESP32_BIN)
	@./$(ESP32_INIT_BIN)
	@./$(SOCKET_CLIENT_BIN)
	@./$(UPDATER_BIN)

clean:
	rm -rf $(OUTPUT_DIR)

