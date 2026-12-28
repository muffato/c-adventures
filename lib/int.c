#include "int.h"
#include "io.h"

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

void lshiftn_uint256_t(struct uint256_t *code, unsigned char n) {
    if (n > 192) {
        code->code4 = code->code1 << (n - 192);
        code->code3 = 0;
        code->code2 = 0;
        code->code1 = 0;
    } else if (n == 192) {
        code->code4 = code->code1;
        code->code3 = 0;
        code->code2 = 0;
        code->code1 = 0;
    } else if (n > 128) {
        code->code4 = code->code2 << (n - 128) | code->code1 >> (192 - n);
        code->code3 = code->code1 << (n - 128);
        code->code2 = 0;
        code->code1 = 0;
    } else if (n == 128) {
        code->code4 = code->code2;
        code->code3 = code->code1;
        code->code2 = 0;
        code->code1 = 0;
    } else if (n > 64) {
        code->code4 = code->code3 << (n - 64) | code->code2 >> (128 - n);
        code->code3 = code->code2 << (n - 64) | code->code1 >> (128 - n);
        code->code2 = code->code1 << (n - 64);
        code->code1 = 0;
    } else if (n == 64) {
        code->code4 = code->code3;
        code->code3 = code->code2;
        code->code2 = code->code1;
        code->code1 = 0;
    } else if (n) {
        code->code4 = (code->code4 << n) | code->code3 >> (64 - n);
        code->code3 = (code->code3 << n) | code->code2 >> (64 - n);
        code->code2 = (code->code2 << n) | code->code1 >> (64 - n);
        code->code1 <<= n;
    }
}

void rshiftn_uint256_t(struct uint256_t *code, unsigned char n) {
    if (n > 192) {
        code->code1 = code->code4 >> (n - 192);
        code->code4 = 0;
        code->code3 = 0;
        code->code2 = 0;
    } else if (n == 192) {
        code->code1 = code->code4;
        code->code2 = 0;
        code->code3 = 0;
        code->code4 = 0;
    } else if (n > 128) {
        code->code1 = code->code3 >> (n - 128) | code->code4 << (192 - n);
        code->code2 = code->code4 >> (n - 128);
        code->code3 = 0;
        code->code4 = 0;
    } else if (n == 128) {
        code->code1 = code->code3;
        code->code2 = code->code4;
        code->code3 = 0;
        code->code4 = 0;
    } else if (n > 64) {
        code->code1 = code->code2 >> (n - 64) | code->code3 << (128 - n);
        code->code2 = code->code3 >> (n - 64) | code->code4 << (128 - n);
        code->code3 = code->code4 >> (n - 64);
        code->code4 = 0;
    } else if (n == 64) {
        code->code1 = code->code2;
        code->code2 = code->code3;
        code->code3 = code->code4;
        code->code4 = 0;
    } else if (n) {
        code->code1 = code->code1 >> n | code->code2 << (64 - n);
        code->code2 = code->code2 >> n | code->code3 << (64 - n);
        code->code3 = code->code3 >> n | code->code4 << (64 - n);
        code->code4 = code->code4 >> n;
    }
}

void or_uint256_t(struct uint256_t *dst, struct uint256_t *src) {
    dst->code1 |= src->code1;
    dst->code2 |= src->code2;
    dst->code3 |= src->code3;
    dst->code4 |= src->code4;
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

size_t fwrite_uint256_t(FILE* out, struct uint256_t *code) {
    size_t n = fwrite_uint64_t(out, code->code4);
    if (!n) {
        return 0;
    }
    n = fwrite_uint64_t(out, code->code3);
    if (!n) {
        return 0;
    }
    n = fwrite_uint64_t(out, code->code2);
    if (!n) {
        return 0;
    }
    return fwrite_uint64_t(out, code->code1);
}

size_t fwrite_uint256_t_n(FILE* out, struct uint256_t *code, unsigned char n) {
    if (n > 32) {
        return 0;
    }
    uint32_t parts[8] = {
        htonl((uint32_t) (code->code4 >> 32)),
        htonl((uint32_t) code->code4),
        htonl((uint32_t) (code->code3 >> 32)),
        htonl((uint32_t) code->code3),
        htonl((uint32_t) (code->code2 >> 32)),
        htonl((uint32_t) code->code2),
        htonl((uint32_t) (code->code1 >> 32)),
        htonl((uint32_t) code->code1),
    };
    return fwrite(parts, 1, n, out);
}

size_t fread_uint256_t(FILE* in, struct uint256_t *code) {
    size_t n = fread_uint64_t(in, &code->code4);
    if (!n) {
        return 0;
    }
    if (code->code4) {
        code->used = 0x0F;
    }
    n = fread_uint64_t(in, &code->code3);
    if (!n) {
        return 0;
    }
    if (!code->code4 && code->code3) {
        code->used = 0x07;
    }
    n = fread_uint64_t(in, &code->code2);
    if (!n) {
        return 0;
    }
    if (!code->code4 && !code->code3) {
        code->used = code->code2 ? 0x03 : 0x01;
    }
    return fread_uint64_t(in, &code->code1);
}
