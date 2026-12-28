
#include "huffman.h"
#include "../lib/int.h"
#include "../lib/io.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fcntl.h>
#include <unistd.h>

#define READ_BUFFER_LENGTH 1024*1024
// unsigned char read_buffer[READ_BUFFER_LENGTH];



/////////////////////////////////////////////////
// Structure to hold information about a node of the Huffman tree.
/////////////////////////////////////////////////

// The tree is binary:
// - leaves will have both `left` and `right` set to NULL. `character` is the byte value
//   represented by this node and `total_count` its occurrence count over the data the encoder
//   was trained on.
// - internal nodes will have both `left` and `right` set to non-NULL values. `character` is
//   not relevant, and `total_count` is the sum of occurrence counts over all the leaves of the
//   subtree.
struct huffman_node {
    unsigned char character;
    size_t total_count;
    struct huffman_node* left;
    struct huffman_node* right;
};

// Print the contents of a node.
static void print_node(FILE* out, const struct huffman_node *node) {
    fprintf(out, "%p, total_count: %zu", (void *) node, node->total_count);
    if (node->left) {
        fprintf(out, " children: (%p,%p)", (void *) node->left, (void *) node->right);
    } else {
        fputc(' ', out);
        print_byte(out, node->character);
    }
}


/////////////////////////////////////////////////
// Structure to hold a queue of Huffman nodes held while building the tree.
/////////////////////////////////////////////////

// Since there are only 256 byte values, there won't be more than 256 elements.
#define MAX_HUFFMAN_NODES 256

// `nodes` is a fixed-size array of MAX_HUFFMAN_NODES nodes.
// The queue supports adding new nodes to the end and popping nodes from the front but popping
// a node doesn't remove it from the array; it just marks it as inactive by advancing the offset.
// Therefore, the first `offset` nodes are inactive but still valid (and can be referenced by a
// pointer) while the next `n` nodes are active and valid.
// All nodes beyond `offset + n - 1` must be ignored.
// This works because we know there won't be more than MAX_HUFFMAN_NODES elements in total.
struct huffman_node_queue {
    struct huffman_node nodes[MAX_HUFFMAN_NODES];
    unsigned short n;
    unsigned short offset;
};

// Add a new (active) node to the queue and return a pointer to it.
static struct huffman_node * add_to_queue(struct huffman_node_queue *queue) {
    if ((queue->offset + queue->n) == MAX_HUFFMAN_NODES) {
        return NULL;
    }
    return &(queue->nodes[queue->offset + queue->n++]);
}

// Pop the first active node from the queue and return a pointer to it.
// This turns it from being "active" to "inactive" by advancing the offset.
static struct huffman_node * pop(struct huffman_node_queue *queue) {
    if (!queue->n) {
        return NULL;
    }
    queue->n--;
    return &(queue->nodes[queue->offset++]);
}

// Return the active node at position i.
static struct huffman_node * get(struct huffman_node_queue *queue, unsigned short i) {
    if (i >= queue->n) {
        return NULL;
    }
    return &(queue->nodes[queue->offset + i]);
}

// Return the `total_count` of the active node at position i.
static size_t get_count(const struct huffman_node_queue *queue, unsigned short i) {
    if (i >= queue->n) {
        return 0;
    }
    return queue->nodes[queue->offset + i].total_count;
}

// Print the contents of the queue.
static void print_queue(FILE* out, const struct huffman_node_queue *queue) {
    fprintf(out, "queue %p: %hu elements, offset %hu\n", (void *) queue, queue->n, queue->offset);
    for(unsigned short i = 0; i < queue->offset + queue->n; i++) {
        const struct huffman_node *node = &queue->nodes[i];
        char status = (i < queue->offset) ? 'I' : 'A';
        fprintf(out, "position %hu (%c) ", i, status);
        print_node(out, node);
        fputc('\n', out);
    }
}


/////////////////////////////////////////////////
// Two queues are used by the encoder: one for the leaves and one for the internal nodes.
/////////////////////////////////////////////////

struct huffman_double_queue {
    struct huffman_node_queue leaves;
    struct huffman_node_queue internal;
};


// Return the `total_count` of the active leaf number i.
static size_t get_leaf_count(const struct huffman_double_queue *queue, unsigned short i) {
    return get_count(&(queue->leaves), i);
}

// Return the `total_count` of the active internal node number i.
static size_t get_internal_count(const struct huffman_double_queue *queue, unsigned short i) {
    return get_count(&(queue->internal), i);
}

// Pop the node with the smallest `total_count` from the double queue.
// Assumes one of the queues is non-empty !
static struct huffman_node * pop_smallest(struct huffman_double_queue *queue) {
    if (!queue->internal.n) {
        return pop(&(queue->leaves));
    }
    if (!queue->leaves.n) {
        return pop(&(queue->internal));
    }
    if (get_leaf_count(queue, 0) <= get_internal_count(queue, 0)) {
        return pop(&(queue->leaves));
    } else {
        return pop(&(queue->internal));
    }
}

// We only ever add *internal* nodes.
static void add_internal_node(struct huffman_double_queue *double_queue, struct huffman_node *leaf1, struct huffman_node *leaf2) {
    struct huffman_node *parent = add_to_queue(&(double_queue->internal));
    parent->total_count = leaf1->total_count + leaf2->total_count;
    parent->left = leaf1;
    parent->right = leaf2;
}

// Specific function to merge two leaves, used when the internal queue is empty.
static void merge_leaves(struct huffman_double_queue *double_queue) {
    struct huffman_node *leaf1 = pop(&(double_queue->leaves));
    struct huffman_node *leaf2 = pop(&(double_queue->leaves));
    add_internal_node(double_queue, leaf1, leaf2);
}

// Specific function to merge two internal nodes, used when the leaves queue is empty.
static void merge_internal_nodes(struct huffman_double_queue *double_queue) {
    struct huffman_node *child1 = pop(&(double_queue->internal));
    struct huffman_node *child2 = pop(&(double_queue->internal));
    add_internal_node(double_queue, child1, child2);
}

// Move on to the next iteration, optionally logging the state of the queues
static void next_iteration(unsigned short *iter, const struct huffman_double_queue *double_queue, FILE* out) {
    if (out) {
        fprintf(out, "Iteration %hu\n", *iter);
        print_queue(out, &(double_queue->leaves));
        print_queue(out, &(double_queue->internal));
    }
    (*iter)++;
}

// The whole recursive merge starts with a list of leaves and no internal nodes, and continues
// until all the leaves have been merged into the internal nodes.
// The `out` parameter is optional and used for logging the progress of the recursive merge.
static struct huffman_node * recursive_merge(struct huffman_double_queue *double_queue, FILE* out) {
    // Assume we start with:
    //  1. at least two leaves
    //  2. all leaves are sorted by `total_count` in ascending order.
    //  3. no internal nodes
    // Invariants:
    //  1. The leaves queue is always sorted by `total_count` in ascending order.
    //  2. The internal queue is always sorted by `total_count` in ascending order.
    //  3. At each step, we merge the two smallest nodes available, prioritizing leaves if counts are equal.
    if (out) {
        fprintf(out, "Starting recursive merge\n");
    }

    // We could do the whole thing with pop_smallest+add_internal_node.
    // I use explicit merge_leaves and merge_internal_nodes calls to convey the first and last
    // merges can only happen in resp. the leaves and internal queues.

    // The first merge is always two leaves, since there are no internal nodes to consider
    unsigned short iter = 1;
    merge_leaves(double_queue);
    next_iteration(&iter, double_queue, out);
    // Right here we don't know how many leaves are left but we know there is exactly one internal
    // node

    // Then we keep on merging until all leaves have been merged into internal nodes
    // Entering this loop means there is at least one leaf, so at least two nodes in total
    while (double_queue->leaves.n) {
        // There are at least two nodes available, so we can find and pop them
        struct huffman_node * leaf1 = pop_smallest(double_queue);
        struct huffman_node * leaf2 = pop_smallest(double_queue);
        // And add one internal node
        add_internal_node(double_queue, leaf1, leaf2);
        // At this point the total number of nodes has decreased by one:
        //  - either there are two fewer leaves and one additional internal node
        //  - or just one fewer leaf
        //  - or just one fewer internal node (only if there were two or more internal nodes in
        //    the first place).
        // Therefore the number of leaves can go down to 0 but the number of internal nodes can't
        next_iteration(&iter, double_queue, out);
    }

    // No leaves left, only internal nodes
    while (double_queue->internal.n > 1) {
        merge_internal_nodes(double_queue);
        next_iteration(&iter, double_queue, out);
    }

    // Only one node left, that's the root !
    return get(&(double_queue->internal), 0);
}


/////////////////////////////////////////////////
// Byte occurrence counts
/////////////////////////////////////////////////

// Increase the byte occurrence count for each byte in the read buffer
static bool count_byte_occurrences(ssize_t n_bytes, const void *read_buffer, void *context) {
    size_t *counts = context;
    const unsigned char *bytes = read_buffer;
    for (ssize_t i = 0; i < n_bytes; i++) {
        if (counts[bytes[i]] == SIZE_MAX) {
            errno = EOVERFLOW;
            return false;
        }
        counts[bytes[i]]++;
    }
    return true;
}


/////////////////////////////////////////////////
// Canonical Huffman codes
/////////////////////////////////////////////////

struct huffman_codeword {
    unsigned char character;
    unsigned char length;
    struct uint256_t code;
};

static int cmp_codewords(const void *a, const void *b) {
    const struct huffman_codeword *aa = (const struct huffman_codeword *)a;
    const struct huffman_codeword *bb = (const struct huffman_codeword *)b;
    if (aa->length < bb->length) return -1;
    if (aa->length > bb->length) return  1;
    if (aa->character < bb->character) return -1;
    if (aa->character > bb->character) return 1;
    return 0;
}

static int cmp_codewords_character(const void *a, const void *b) {
    const struct huffman_codeword *aa = (const struct huffman_codeword *)a;
    const struct huffman_codeword *bb = (const struct huffman_codeword *)b;
    if (aa->character < bb->character) return -1;
    if (aa->character > bb->character) return 1;
    return 0;
}

static void set_codewords_length_rec(struct huffman_codeword (*code_map)[256], const struct huffman_node *node, unsigned char length) {
    if (node->left) {
        set_codewords_length_rec(code_map, node->left, length+1);
        set_codewords_length_rec(code_map, node->right, length+1);
    } else {
        (*code_map)[node->character].length = length;
    }
}

static void set_canonical_codewords(struct huffman_codeword (*code_map)[256]) {
    qsort(code_map, 256, sizeof(struct huffman_codeword), cmp_codewords);
    struct uint256_t code = {0};
    unsigned char length = 0;
    unsigned short i = 0;
    for(; i < 256; i++) {
        if ((*code_map)[i].length) {
            break;
        }
    }
    for(; i < 256; i++) {
        for(; length < (*code_map)[i].length; length++) {
            lshift_uint256_t(&code);
        }
        (*code_map)[i].code = code;
        increment_uint256_t(&code);
    }
    qsort(code_map, 256, sizeof(struct huffman_codeword), cmp_codewords_character);
}

static size_t map_codes_rec(struct huffman_codeword (*code_map)[256], const struct huffman_node *node, char (*buffer)[256], unsigned char buffer_pos, struct uint256_t *code, FILE* out) {
    size_t output_size = 0;
    fputs("code for ", out);
    if (node->left) {
        fputs("internal node", out);
    } else {
        print_byte(out, node->character);
    }
    fprintf(out, ": %s // ", *buffer);
    fprintf_hex_uint256_t(out, code);
    fprintf(out, " (%zu)\n", node->total_count);

    if (node->left) {
        struct uint256_t newcode = *code;
        lshift_uint256_t(&newcode);
        (*buffer)[buffer_pos] = '0';
        (*buffer)[buffer_pos+1] = 0;
        output_size += map_codes_rec(code_map, node->left, buffer, buffer_pos+1, &newcode, out);
        increment_uint256_t(&newcode);
        (*buffer)[buffer_pos] = '1';
        (*buffer)[buffer_pos+1] = 0;
        output_size += map_codes_rec(code_map, node->right, buffer, buffer_pos+1, &newcode, out);
    } else {
        (*code_map)[node->character].length = buffer_pos;
        (*code_map)[node->character].code = *code;
        output_size = buffer_pos * node->total_count;
    }
    return output_size;
}

static size_t set_codewords(struct huffman_codeword (*code_map)[256], const struct huffman_node *root) {
    char buffer[256];
    for(unsigned short i = 0; i < 256; i++) {
        (*code_map)[i].character = (unsigned char) i;
        (*code_map)[i].length = 0;
        (*code_map)[i].code = (struct uint256_t){0};
    }
    buffer[0] = 0;
    struct uint256_t code = {0};
    return map_codes_rec(code_map, root, &buffer, 0, &code, stderr);
}

static int cmp(const void *a, const void *b) {
    const struct huffman_node *aa = (const struct huffman_node *)a;
    const struct huffman_node *bb = (const struct huffman_node *)b;
    if (aa->total_count < bb->total_count) return -1;
    if (aa->total_count > bb->total_count) return  1;
    if (aa->character < bb->character) return -1;
    if (aa->character > bb->character) return 1;
    return 0;
}

static void encode_huffman_v1(FILE* out, struct huffman_codeword (*code_map)[256], size_t input_size, FILE* fd_in);

int huffman_encode(int fd) {

    size_t counts[256] = {0};
    ssize_t input_size = read_file(fd, READ_BUFFER_LENGTH, count_byte_occurrences, counts);
    if (input_size < 0) {
        perror(NULL);
        return 1;
    }
    if (!input_size) return 0;

    struct huffman_double_queue double_queue = {0};
    for(unsigned short i = 0; i < 256; i++) {
        if (counts[i] == 0) continue;
        fputs("char ", stderr);
        print_byte(stderr, (unsigned char) i);
        fprintf(stderr, ": %zu\n", counts[i]);
        struct huffman_node *node = add_to_queue(&(double_queue.leaves));
        node->character = (unsigned char) i;
        node->total_count = counts[i];
    }

    fprintf(stderr, "Before sorting\n");
    print_queue(stderr, &(double_queue.leaves));
    qsort(&(double_queue.leaves), double_queue.leaves.n, sizeof(struct huffman_node), cmp);
    fprintf(stderr, "After sorting\n");
    print_queue(stderr, &(double_queue.leaves));

    struct huffman_node *root = recursive_merge(&double_queue, stderr);
    struct huffman_codeword code_map[256] = {0};
    size_t reduced_size = set_codewords(&code_map, root);
    struct huffman_codeword canonical_code_map[256] = {0};
    for(unsigned short i = 0; i < 256; i++) {
        canonical_code_map[i].character = (unsigned char) i;
    }
    set_codewords_length_rec(&canonical_code_map, root, 0);
    set_canonical_codewords(&canonical_code_map);

    for(unsigned short i = 0; i < 256; i++) {
        if (code_map[i].character != (unsigned char) i) {
            fprintf(stderr, "Mismatch at code_map index %u: expected character %u, got %u\n", i, i, code_map[i].character);
        }
        if (canonical_code_map[i].character != (unsigned char) i) {
            fprintf(stderr, "Mismatch at canonical_code_map index %u: expected character %u, got %u\n", i, i, canonical_code_map[i].character);
        }
        if (canonical_code_map[i].length != code_map[i].length) {
            fprintf(stderr, "Mismatch for index %u: canonical length %u vs %u\n", i, code_map[i].length, canonical_code_map[i].length);
        }
        if (!code_map[i].length) {
            continue;
        }
        fprintf(stderr, "char ");
        print_byte(stderr, code_map[i].character);
        fprintf(stderr, ": length %u, code ", code_map[i].length);
        fprintf_hex_uint256_t(stderr, &code_map[i].code);
        fprintf(stderr, " bit %d, canonical code ", __builtin_clzll(code_map[i].code.code1));
        fprintf_hex_uint256_t(stderr, &canonical_code_map[i].code);
        fprintf(stderr, " bit %d\n", __builtin_clzll(canonical_code_map[i].code.code1));
    }

    size_t reduced_size_bytes = (reduced_size + 7) >> 3;
    double gain = 100.0 * (double)((size_t) input_size - reduced_size_bytes) / (double)input_size;
    fprintf(stderr, "%zd input bytes, %zu output bits, %zu output bytes, %.2g%% reduction\n", input_size, reduced_size, reduced_size_bytes, gain);

    lseek(fd, 0, SEEK_SET);
    FILE* fp = fdopen(fd, "rb");
    encode_huffman_v1(stdout, &code_map, (size_t) input_size, fp);
    fclose(fp);

    return 0;
}

static void print_encoded_stream(FILE* out, struct huffman_codeword (*code_map)[256], FILE* fd_in) {
    int c;
    struct uint256_t buffer = {0};
    unsigned short buffer_pos = 0;
    size_t total_bits = 0;
    size_t total_bytes = 0;
    while ((c = fgetc(fd_in)) != EOF) {
        unsigned char ch = (unsigned char) c;
        struct uint256_t code = (*code_map)[ch].code;
        unsigned char length = (*code_map)[ch].length;
        print_byte(stderr, ch);
        fprintf(stderr, " -> (%d) ", length);
        total_bits += length;
        fprintf_hex_uint256_t(stderr, &code);
        fputc('\n', stderr);

        // `code` needs to be shifted left by `256 - length + buffer_pos` bits
        // then logically OR-ed with `buffer` and `buffer_pos` incremented by `length`
        // If `buffer_pos` goes over 256, print the whole buffer and shift it left by 256
        while (buffer_pos >= 64 && (((unsigned short) buffer_pos) + ((unsigned short) length)) > 256) {
            // fprintf(stderr, "Take 64 bits off the buffer\nBefore: (%d) ", buffer_pos);
            // fprintf_hex_uint256_t(stderr, &buffer);
            // Take 64 bits off the buffer
            fwrite_uint64_t(out, buffer.code4);
            total_bytes += 8;
            lshiftn_uint256_t(&buffer, 64);
            buffer_pos -= 64;
            // fprintf(stderr, " / After: (%d) ", buffer_pos);
            // fprintf_hex_uint256_t(stderr, &buffer);
            // fprintf(stderr, "\n");
        }

        if ((buffer_pos + ((unsigned short) length)) > 256) {
            // The buffer can't fit the entire code
            unsigned char excess = (unsigned char) ((length-192) - (64-buffer_pos));
            // fprintf(stderr, "Buffer can't fit entire code, excess: %d\nCode -> ", excess);
            // Fill the buffer with as much of the code as possible
            rshiftn_uint256_t(&code, excess);
            // fprintf_hex_uint256_t(stderr, &code);
            // fprintf(stderr, "\nBuffer (%d) before OR: ", buffer_pos);
            // fprintf_hex_uint256_t(stderr, &buffer);
            or_uint256_t(&buffer, &code);
            // fprintf(stderr, " / After OR ");
            // fprintf_hex_uint256_t(stderr, &buffer);
            fwrite_uint256_t(out, &buffer);
            total_bytes += 32;
            buffer = (*code_map)[ch].code;
            lshiftn_uint256_t(&buffer, (unsigned char) (256 - excess));
            buffer_pos = excess;
            // fprintf(stderr, "\nNew buffer (%d): ", buffer_pos);
            // fprintf_hex_uint256_t(stderr, &buffer);
            // fprintf(stderr, "\n");

        } else {
            // The buffer can fit the entire code
            // fprintf(stderr, "Add to buffer\nCode (%d)-> ", length);
            lshiftn_uint256_t(&code, (unsigned char) (256 - buffer_pos - length));
            // fprintf_hex_uint256_t(stderr, &code);
            // fprintf(stderr, "\nBuffer before OR: (%d) ", buffer_pos);
            // fprintf_hex_uint256_t(stderr, &buffer);
            or_uint256_t(&buffer, &code);
            buffer_pos += length;
            // fprintf(stderr, " / After OR: (%d) ", buffer_pos);
            // fprintf_hex_uint256_t(stderr, &buffer);
            // fprintf(stderr, "\n");

            if (buffer_pos == 256) {
                fwrite_uint256_t(out, &buffer);
                total_bytes += 32;
                buffer = (struct uint256_t) {0};
                buffer_pos = 0;
                // fprintf(stderr, "Flush buffer\n");
            }
        }
    }
    if (buffer_pos > 0) {
        // buffer_pos is less than 256
        unsigned char n = (unsigned char) ((buffer_pos + 7) >> 3);
        fprintf(stderr, "Final buffer (%d=%d) ", buffer_pos, n);
        fprintf_hex_uint256_t(stderr, &buffer);
        fprintf(stderr, "\n");
        fwrite_uint256_t_n(out, &buffer, n);
        total_bytes += n;
    }
    fprintf(stderr, "Total bits written: %zu\n", total_bits);
    fprintf(stderr, "Total bytes written: %zu\n", total_bytes);
}

static void encode_huffman_v1(FILE* out, struct huffman_codeword (*code_map)[256], size_t input_size, FILE* fd_in) {
    fputs("HUFF", out);
    fputc(1, out);
    for(unsigned short i = 0; i < 256; i++) {
        fputc((*code_map)[i].length, out);
        fwrite_uint256_t(out, &((*code_map)[i].code));
    }
    for(unsigned short i = 0; i < 16; i++) {
        fputc(0xFF, out);
    }
    fwrite_uint64_t(out, input_size);
    for(unsigned short i = 0; i < 16; i++) {
        fputc(0xFF, out);
    }
    print_encoded_stream(out, code_map, fd_in);
}

static void encode_huffman_v2(FILE* out, struct huffman_codeword (*code_map)[256], size_t input_size, FILE* fd_in) {
    fputs("HUFF", out);
    fputc(2, out);
    for(unsigned short i = 0; i < 256; i++) {
        fputc((*code_map)[i].length, out);
    }
    fwrite_uint64_t(out, input_size);
    print_encoded_stream(out, code_map, fd_in);
}

static void read_encoded_stream(FILE* in, struct huffman_codeword (*code_map)[256]) {
}

static void decode_huffman_v1(FILE* in) {
    struct huffman_codeword code_map[256];
    for(unsigned short i = 0; i < 256; i++) {
        int length = fgetc(in);
        if (length == EOF) {
            fprintf(stderr, "Could not read the length of the codeword n˚%d\n", i);
        }
        code_map[i].length = (unsigned char) length;
        size_t n = fread_uint256_t(in, &(code_map[i].code));
        if (!n) {
            fprintf(stderr, "Could not read the codeword n˚%d\n", i);
        }
        code_map[i].character = (unsigned char) i;
    }
    read_encoded_stream(in, &code_map);
}

static void decode_huffman_v2(FILE* in) {
    struct huffman_codeword code_map[256];
    for(unsigned short i = 0; i < 256; i++) {
        int length = fgetc(in);
        if (length == EOF) {
            fprintf(stderr, "Could not read the length of the codeword n˚%d\n", i);
        }
        code_map[i].length = (unsigned char) length;
        code_map[i].character = (unsigned char) i;
    }
    set_canonical_codewords(&code_map);
    read_encoded_stream(in, &code_map);
}

static void decode_huffman(FILE* in) {
    unsigned char magic[4];
    size_t n = fread(magic, sizeof(magic), 1, in);
    if (!n) {
        fprintf(stderr, "Could not read the four magic bytes\n");
        return;
    }
    if (magic[0] != 'H' || magic[1] != 'U' || magic[2] != 'F' || magic[3] != 'F') {
        fprintf(stderr, "Wrong magic bytes. Was expecting 'HUFF', got ");
        print_byte(stderr, magic[0]);
        fputc(' ', stderr);
        print_byte(stderr, magic[1]);
        fputc(' ', stderr);
        print_byte(stderr, magic[2]);
        fputc(' ', stderr);
        print_byte(stderr, magic[3]);
        fputc('\n', stderr);
        return;
    }
    int version = fgetc(in);
    if (version == EOF) {
        fprintf(stderr, "Could not read the format version\n");
        return;
    }
    if (version == 1) {
        decode_huffman_v1(in);
    } else if (version == 2) {
        decode_huffman_v2(in);
    } else {
        fprintf(stderr, "Unsupported format version %d\n", version);
    }
}

int main(int argc, char *argv[]) {

    if (argc != 2) {
        fprintf(stderr, "Usage: %s <input_text>\n", argv[0]);
        return 1;
    }

    int fd = open(argv[1], O_RDONLY);
    huffman_encode(fd);
    close(fd);
}
