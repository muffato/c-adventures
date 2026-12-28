#ifndef INT_H
#define INT_H

#include <stdint.h> // uint64_t
#include <stdio.h>  // FILE

/////////////////////////////////////////////////
// uint256_t
/////////////////////////////////////////////////

struct uint256_t {
    uint64_t code1;
    uint64_t code2;
    uint64_t code3;
    uint64_t code4;
};

// Increment the uint256_t value by 1 and return the carry
unsigned char increment_uint256_t(struct uint256_t *code);

// Left shift the uint256_t value by 1 bit and return the carry
unsigned char lshift_uint256_t(struct uint256_t *code);

// Print the uint256_t value in hexadecimal format to the specified output stream
int fprintf_hex_uint256_t(FILE* out, struct uint256_t *code);

#endif
