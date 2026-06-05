CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -Iinclude
SRC = $(wildcard src/*.c)
OBJ = $(patsubst src/%.c,build/%.o,$(SRC))
TARGET = build/schedule
LDLIBS = -lncursesw

.PHONY: all release debug clean run

all: release

release: CFLAGS += -O2
release: $(TARGET)

debug: CFLAGS += -g -O0 -DDEBUG
debug: $(TARGET)

$(TARGET): $(OBJ)
	mkdir -p build
	$(CC) $(CFLAGS) $(OBJ) -o $@ $(LDLIBS)

build/%.o: src/%.c include/schedule.h
	mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

build:
	mkdir -p build

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(OBJ) $(TARGET)

fixtime:
	find . -type f -exec touch {} +
