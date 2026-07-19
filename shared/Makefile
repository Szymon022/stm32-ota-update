CC = gcc
C_FLAGS = -Wall -Wextra -Wpedantic

ROOT_DIR = ..
SHARED_DIR = .
TESTS_DIR = $(SHARED_DIR)/tests

# test framework sources
TEST_FRAMEWORK_DIR = $(ROOT_DIR)/libs/unity
TEST_FRAMEWORK_SOURCES = $(TEST_FRAMEWORK_DIR)/unity.c
TEST_FRAMEWORK_INCLUDES = $(TEST_FRAMEWORK_DIR)
TEST_FRAMEWORK_FLAGS = -Iunity

# unit test sources
TEST_SOURCES = $(TESTS_DIR)/datastructures/circular_buffer_test.c

# this module sources
SHARED_SOURCES = $(SHARED_DIR)/datastructures/Src/circular_buffer.c
SHARED_INCLUDES = $(SHARED_DIR)/datastructures/Inc

BUILD_DIR = $(SHARED_DIR)/build/tests
TARGET = $(BUILD_DIR)/shared_unit_tests

# combine all souces and includes
SOURCES = $(TEST_FRAMEWORK_SOURCES) $(TEST_SOURCES) $(SHARED_SOURCES)
INCLUDES = $(TEST_FRAMEWORK_INCLUDES) $(SHARED_INCLUDES)
INCLUDES_FLAGS = $(addprefix -I, $(INCLUDES)) $(TEST_FRAMEWORK_FLAGS)

all: clean $(TARGET) run

$(TARGET): $(SOURCES) $(INCLUDES) 
	mkdir -p $(BUILD_DIR)
	$(CC) $(C_FLAGS) $(INCLUDES_FLAGS) $(SOURCES) -o $(TARGET)

run:
	./$(TARGET)

clean:
	rm -rf $(BUILD_DIR)

