#include <errno.h>
#include <limits.h>
#include <stdlib.h>

#include "io.h"


ssize_t read_file(
    int fd,
    size_t chunk_size,
    bool (*read_file_callback)(ssize_t n_bytes, const unsigned char *read_buffer)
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
    unsigned char *read_buffer = malloc(chunk_size);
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
        bool status = read_file_callback(n_bytes, read_buffer);
        if (!status) {
            goto free_buffer_and_return_error;
        }
        input_size += n_bytes;
    }
    if (n_bytes < 0) {
        goto free_buffer_and_return_error;
    }
    bool status = read_file_callback(0, NULL);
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
