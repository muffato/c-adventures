#include "int.h"

#include <inttypes.h>
#include <stdint.h>


/////////////////////////////////////////////////
// uint256_t
/////////////////////////////////////////////////

// Increment the uint256_t value by 1 and return the carry
unsigned char increment_uint256_t(struct uint256_t *code) {
    code->code1++;
    if (!code->code1) {
        code->code2++;
        if (!code->code2) {
            code->code3++;
            if (!code->code3) {
                code->code4++;
                if (!code->code4) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

unsigned char lshift_uint256_t(struct uint256_t *code) {
    uint64_t mask = UINT64_C(1) << 63;
    unsigned char carry_out = 0;
    if (code->code4 & mask) {
        carry_out = 1;
    }
    code->code4 <<= 1;
    if (code->code3 & mask) {
        code->code4 |= 1;
    }
    code->code3 <<= 1;
    if (code->code2 & mask) {
        code->code3 |= 1;
    }
    code->code2 <<= 1;
    if (code->code1 & mask) {
        code->code2 |= 1;
    }
    code->code1 <<= 1;

    return carry_out;
}

int fprintf_hex_uint256_t(FILE* out, struct uint256_t *code) {
    if (code->code4) {
        return fprintf(out, "%#" PRIx64 "%016" PRIx64 "%016" PRIx64 "%016" PRIx64, code->code4, code->code3, code->code2, code->code1);
    } else if (code->code3) {
        return fprintf(out, "%#" PRIx64 "%016" PRIx64 "%016" PRIx64, code->code3, code->code2, code->code1);
    } else if (code->code2) {
        return fprintf(out, "%#" PRIx64 "%016" PRIx64, code->code2, code->code1);
    } else {
        return fprintf(out, "%#" PRIx64, code->code1);
    }
}

