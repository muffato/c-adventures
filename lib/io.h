#ifndef LIB_IO_H
#define LIB_IO_H

#include <stdbool.h>
#include <unistd.h>

// This function will read the file one chunk at the time, calling the callback on each of them.
// The function returns the total number of bytes read upon success, or -1 on failure. It never
// returns a partial byte count, and errno is set appropriately on failure.
//
// The callback must return false to abort reading (and set errno to a meaningful value), and
// true to continue.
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
    bool (*read_file_callback)(ssize_t n_bytes, const unsigned char *read_buffer)
);

#endif
