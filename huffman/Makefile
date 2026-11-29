CC = gcc
CFLAGS = -Wall -Wextra -Wconversion -std=c11
SRC = $(wildcard *.c)
OBJ = $(SRC:.c=.o)
TARGET = huffman

$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJ) $(TARGET)

.PHONY: clean
