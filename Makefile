
CC = gcc

CFLAGS = -std=gnu11 -Wall -Wextra -g -Iinclude

LDLIBS = -lm

TARGET = civil_status

SOURCES = src/main.c src/config.c src/ipc.c src/data.c src/supervisor.c

OBJECTS = $(SOURCES:.c=.o)

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(OBJECTS) -o $(TARGET) $(LDLIBS)

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET) config.txt

clean:
	rm -f $(OBJECTS) $(TARGET)
