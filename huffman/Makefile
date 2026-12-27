CFLAGS = -Wall -Wextra -Wconversion -Wpedantic -Wshadow -Wmissing-prototypes -Wstrict-prototypes -Wformat=2 -std=c11
SRC = huffman.c ../lib/int.c ../lib/io.c
OBJ = $(SRC:.c=.o)
ASM = $(SRC:.c=.s)
TARGET = huffman

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

%.s: %.c
	$(CC) $(CFLAGS) -S $< -o $@

assembly: $(ASM)

clean:
	rm -f $(OBJ) $(ASM) $(TARGET)

.PHONY: all assembly clean
