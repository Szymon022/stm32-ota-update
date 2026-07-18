CC = gcc

C_FLAGS = -Wall -Wextra

C_SOURCES = ../Drivers/uart/Src/circular_buffer.c
C_INCLUDES = -I../Drivers/uart/Inc

TEST_SOURCES = ./unity/unity.c \
				./Drivers/uart/circular_buffer_test.c 

TEST_INCLUDES = -Iunity

BUILD_DIR = ../build/tests

TARGET = unit_tests

all: clean $(BUILD_DIR)/$(TARGET) run

$(BUILD_DIR)/$(TARGET): $(TEST_SOURCES) $(C_SOURCES)
	mkdir -p $(BUILD_DIR)
	$(CC) $(C_FLAGS) $(C_INCLUDES) $(TEST_INCLUDES) $(C_SOURCES) $(TEST_SOURCES) -o $(BUILD_DIR)/$(TARGET)

run:
	./$(BUILD_DIR)/$(TARGET)

clean:
	rm -rf $(BUILD_DIR)

