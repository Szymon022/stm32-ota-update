CC_FLAGS = -Wall -Wextra -Wpedantic
CC_DEFINES = -DUNITY_OUTPUT_COLOR
CC = gcc $(CC_FLASH) $(CC_DEFINES)

INCLUDES =  ../../libs/unity \
			../datastructures/Inc \

SOURCES = $(wildcard ../datastructures/Src/*.c) \
			$(wildcard ../uart/Src/*.c)

TEST_SOURCES = ../../libs/unity/unity.c \
			./runner.c \
			$(wildcard ./datastructures/*.c)

ALL_SOURCES = $(SOURCES) $(TEST_SOURCES)
INCLUDE_FLAGS = $(addprefix -I, $(INCLUDES))

OUTPUT_DIR = ./build/tests
TARGET = $(OUTPUT_DIR)/runner

all: clean $(TARGET)
	@echo "----Running /shared unit tests----"
	@./$(TARGET)

$(TARGET): $(ALL_SOURCES) $(INCLUDES)
	mkdir -p $(OUTPUT_DIR)
	$(CC) $(INCLUDE_FLAGS) $(ALL_SOURCES) -o $@

clean:
	rm -rf $(OUTPUT_DIR)

