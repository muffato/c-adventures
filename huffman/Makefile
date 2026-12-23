CC = gcc
CFLAGS = -Wall -Wextra -Wconversion -std=c11
SRC = $(wildcard *.c)
OBJ = $(SRC:.c=.o)
ASM = $(SRC:.c=.s)
TARGET = huffman

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

%.s: %.c
	$(CC) $(CFLAGS) -S $< -o $@

assembly: $(ASM)

clean:
	rm -f $(OBJ) $(ASM) $(TARGET)

.PHONY: all assembly clean
