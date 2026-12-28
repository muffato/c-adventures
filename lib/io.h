#ifndef LIB_IO_H
#define LIB_IO_H

#include <stdbool.h>    // bool
#include <stddef.h>     // size_t
#include <stdint.h>     // uint64_t
#include <stdio.h>      // FILE

#include <sys/types.h>  // ssize_t

// Read a file in chunks and call the provided callback for each chunk.
//
// The function returns the total number of bytes read upon success, or -1 on failure. It never
// returns a partial byte count, and errno is set appropriately on failure.
//
// The callback must return false to abort reading (and set errno to a meaningful value), and
// true to continue.
// context is passed unchanged to every callback, including the final call. It may be NULL.
// The caller owns the context and must keep it valid until read_file returns. For local state,
// pass its address as context and cast the callback's context argument to the appropriate type.
// The read buffer must not be written to by the callback, and must not be freed.
// Callbacks must not expect the read buffer to remain identical across calls, or valid after the
// callback returns.
//
// Once the file is successfully read to the end, the callback is called one last time with
// n_bytes==0 and read_buffer==NULL. The return value of this final call is subject to the same
// rules as previous calls.
// All previous calls are guaranteed to have n_bytes>0 and read_buffer!=NULL.
// Even if read_file eventually fails and returns -1, the position in the file may have advanced
// and the callback may have been called.
//
// errno values set by read_file include:
//  - EINVAL: Invalid argument (e.g., NULL callback, zero chunk size, too large chunk size)
//  - ENOMEM: Memory allocation failure
//  - EOVERFLOW: Byte count exceeds SSIZE_MAX
// Other errno values may be set by the underlying read and read_file_callback calls.

ssize_t read_file(
    int fd,
    size_t chunk_size,
    bool (*read_file_callback)(ssize_t n_bytes, const void *read_buffer, void *context),
    void *context
);

// Safely print an unsigned char, without triggering weird behavior for non-printable characters
void print_byte(FILE *stream, unsigned char c);

// Serialisation and deserialisation of an uint64_t
// Ensure bit order on disk is big-endian
size_t fwrite_uint64_t(FILE* out, uint64_t val);
size_t fread_uint64_t(FILE* in, uint64_t *val);

#endif
