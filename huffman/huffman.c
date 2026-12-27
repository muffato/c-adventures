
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

size_t counts[256] = {0};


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

// Reset the byte occurrence counts
static void reset_byte_occurrences(void) {
    for (unsigned short i = 0; i < 256; i++) {
        counts[i] = 0;
    }
}

// Increase the byte occurrence count for each byte in the read buffer
static bool count_byte_occurrences(ssize_t n_bytes, const void *read_buffer) {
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
    unsigned short length;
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

static void set_codewords_length_rec(struct huffman_codeword (*code_map)[256], const struct huffman_node *node, unsigned short length) {
    if (node->left) {
        set_codewords_length_rec(code_map, node->left, length+1);
        set_codewords_length_rec(code_map, node->right, length+1);
    } else {
        (*code_map)[node->character].length = length;
    }
}

static void set_canonical_codewords(struct huffman_codeword (*code_map)[256], const struct huffman_node *root) {
    for(unsigned short i = 0; i < 256; i++) {
        (*code_map)[i].character = (unsigned char) i;
    }
    set_codewords_length_rec(code_map, root, 0);
    qsort(code_map, 256, sizeof(struct huffman_codeword), cmp_codewords);
    struct uint256_t code = {0};
    unsigned short length = 0;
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

static size_t map_codes_rec(struct huffman_codeword (*code_map)[256], const struct huffman_node *node, char (*buffer)[260], unsigned short buffer_pos, struct uint256_t *code, FILE* out) {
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
    char buffer[260];
    for(unsigned short i = 0; i < 256; i++) {
        (*code_map)[i].character = (unsigned char) i;
        (*code_map)[i].length = 0;
        (*code_map)[i].code = (struct uint256_t){0};
    }
    buffer[0] = 0;
    struct uint256_t code = {0};
    return map_codes_rec(code_map, root, &buffer, 0, &code, stdout);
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

int huffman_encode(int fd) {

    reset_byte_occurrences();
    ssize_t input_size = read_file(fd, READ_BUFFER_LENGTH, count_byte_occurrences);
    if (input_size < 0) {
        perror(NULL);
        return 1;
    }
    if (!input_size) return 0;

    struct huffman_double_queue double_queue = {0};
    for(unsigned short i = 0; i < 256; i++) {
        if (counts[i] == 0) continue;
        fputs("char ", stdout);
        print_byte(stdout, (unsigned char) i);
        printf(": %zu\n", counts[i]);
        struct huffman_node *node = add_to_queue(&(double_queue.leaves));
        node->character = (unsigned char) i;
        node->total_count = counts[i];
    }

    printf("Before sorting\n");
    print_queue(stdout, &(double_queue.leaves));
    qsort(&(double_queue.leaves), double_queue.leaves.n, sizeof(struct huffman_node), cmp);
    printf("After sorting\n");
    print_queue(stdout, &(double_queue.leaves));

    struct huffman_node *root = recursive_merge(&double_queue, stdout);
    struct huffman_codeword code_map[256] = {0};
    size_t reduced_size = set_codewords(&code_map, root);
    struct huffman_codeword canonical_code_map[256] = {0};
    set_canonical_codewords(&canonical_code_map, root);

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
        printf("char ");
        print_byte(stdout, code_map[i].character);
        printf(": length %u, code ", code_map[i].length);
        fprintf_hex_uint256_t(stdout, &code_map[i].code);
        printf(" bit %d, canonical code ", __builtin_clzll(code_map[i].code.code1));
        fprintf_hex_uint256_t(stdout, &canonical_code_map[i].code);
        printf(" bit %d\n", __builtin_clzll(canonical_code_map[i].code.code1));
    }

    size_t reduced_size_bytes = reduced_size >> 3;
    double gain = 100.0 * (double)((size_t) input_size - reduced_size_bytes) / (double)input_size;
    printf("%zd input bytes, %zu output bits, %zu output bytes, %.2g%% reduction\n", input_size, reduced_size, reduced_size_bytes, gain);
    return 0;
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
