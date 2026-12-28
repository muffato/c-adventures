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

// Left shift the uint256_t value by n bits
void lshiftn_uint256_t(struct uint256_t *code, unsigned char n);
void rshiftn_uint256_t(struct uint256_t *code, unsigned char n);

// In-place logical OR of `dst` with `src`
void or_uint256_t(struct uint256_t *dst, struct uint256_t *src);

// Print the uint256_t value in hexadecimal format to the specified output stream
int fprintf_hex_uint256_t(FILE* out, struct uint256_t *code);

// Serialisation and deserialisation of a uint256_t
// All of it
size_t fwrite_uint256_t(FILE* out, struct uint256_t *code);
// First n bytes
size_t fwrite_uint256_t_n(FILE* out, struct uint256_t *code, unsigned char n);
size_t fread_uint256_t(FILE* in, struct uint256_t *code);

#endif
