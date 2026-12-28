#include "io.h"

#include <arpa/inet.h>  // htonl and ntohl
#include <errno.h>      // errno and all E*
#include <limits.h>     // SSIZE_MAX
#include <stdbool.h>    // bool
#include <stdio.h>      // FILE and all print functions
#include <stdlib.h>     // malloc and free
#include <unistd.h>     // read

// Read a file in chunks and call the provided callback for each chunk.
ssize_t read_file(
    int fd,
    size_t chunk_size,
    bool (*read_file_callback)(ssize_t n_bytes, const void *read_buffer, void *context),
    void *context
) {
    if (!read_file_callback) {
        errno = EINVAL;
        return -1;
    }
    if (!chunk_size) {
        errno = EINVAL;
        return -1;
    }
    if (chunk_size > SSIZE_MAX) {
        errno = EINVAL;
        return -1;
    }
    void *read_buffer = malloc(chunk_size);
    int errno_bak;  // For use in the free_buffer_and_return_error block
    if (!read_buffer) {
        errno = ENOMEM;
        return -1;
    }
    ssize_t input_size = 0;
    ssize_t n_bytes;
    while ((n_bytes = read(fd, read_buffer, chunk_size)) > 0) {
        // We've got to check that adding n_bytes to input_size won't overflow ssize_t
        if (input_size > (SSIZE_MAX - n_bytes)) {
            // If it does, no need to call the callback
            errno = EOVERFLOW;
            goto free_buffer_and_return_error;
        }
        bool status = read_file_callback(n_bytes, read_buffer, context);
        if (!status) {
            goto free_buffer_and_return_error;
        }
        input_size += n_bytes;
    }
    if (n_bytes < 0) {
        goto free_buffer_and_return_error;
    }
    bool status = read_file_callback(0, NULL, context);
    if (!status) {
        goto free_buffer_and_return_error;
    }
    free(read_buffer);
    return input_size;

free_buffer_and_return_error:
    // In case `free` modifies errno
    errno_bak = errno;
    free(read_buffer);
    errno = errno_bak;
    return -1;
}


// Safely print an unsigned char, without triggering weird behavior for non-printable characters
void print_byte(FILE *stream, unsigned char c)
{
    static const char *const names[32] = {
        "NUL", "SOH", "STX", "ETX", "EOT", "ENQ", "ACK", "BEL",
        "BS",  "HT",  "LF",  "VT",  "FF",  "CR",  "SO",  "SI",
        "DLE", "DC1", "DC2", "DC3", "DC4", "NAK", "SYN", "ETB",
        "CAN", "EM",  "SUB", "ESC", "FS",  "GS",  "RS",  "US"
    };

    if (c < 32) {
        fprintf(stream, "<%s>", names[c]);
    } else if (c == 127) {
        fputs("<DEL>", stream);
    } else if (c < 127) {
        fputc('\'', stream);
        fputc(c, stream);
        fputc('\'', stream);
    } else {
        fprintf(stream, "<0x%02X>", c);
    }
}

size_t fwrite_uint64_t(FILE* out, uint64_t val) {
    uint32_t parts[2] = {
        htonl((uint32_t) (val >> 32)),
        htonl((uint32_t) val),
    };
    return fwrite(parts, sizeof(parts), 1, out);
}

size_t fread_uint64_t(FILE* in, uint64_t *val) {
    uint32_t parts[2];
    size_t n = fread(parts, sizeof(parts), 1, in);
    if (n) {
        *val = (((uint64_t) ntohl(parts[0])) << 32) | ntohl(parts[1]);
    }
    return n;
}
