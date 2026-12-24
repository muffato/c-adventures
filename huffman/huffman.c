
#include "huffman.h"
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

// or by merging a leaf and an internal node
static void merge_leaf_internal_node(struct huffman_double_queue *double_queue) {
    struct huffman_node *child1 = pop(&(double_queue->leaves));
    struct huffman_node *child2 = pop(&(double_queue->internal));
    if (child1->total_count <= child2->total_count) {
        add_internal_node(double_queue, child1, child2);
    } else {
        add_internal_node(double_queue, child2, child1);
    }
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

    // The first merge is always two leaves, since there are no internal nodes to consider
    unsigned short iter = 1;
    merge_leaves(double_queue);
    next_iteration(&iter, double_queue, out);

    // Then we keep on merging until all leaves have been merged into internal nodes
    while (double_queue->leaves.n) {

        if (double_queue->leaves.n == 1) {
            if (double_queue->internal.n == 1) {
                // Only 1 node in each queue. Merge them
                merge_leaf_internal_node(double_queue);

            } else {
                // One leaf but at least two internal nodes
                // The first internal node must be selected, the question is about the next
                // internal node versus the (only) leaf
                if (get_leaf_count(double_queue, 0) <= get_internal_count(double_queue, 1)) {
                    merge_leaf_internal_node(double_queue);
                } else {
                    merge_internal_nodes(double_queue);
                }
            }

        } else if (double_queue->internal.n == 1) {
            // There's been a single merge so far, only one internal node exists
            // The only options are internal+leaf or leaf+leaf
            if (get_leaf_count(double_queue, 1) <= get_internal_count(double_queue, 0)) {
                merge_leaves(double_queue);
            } else {
                merge_leaf_internal_node(double_queue);
            }

        } else {
            // There's at least two leaves and at least two internal nodes
            // Need to compare all
            if (get_leaf_count(double_queue, 0) <= get_internal_count(double_queue, 0)) {
                if (get_leaf_count(double_queue, 1) <= get_internal_count(double_queue, 0)) {
                    merge_leaves(double_queue);
                } else {
                    merge_leaf_internal_node(double_queue);
                }
            } else {
                if (get_leaf_count(double_queue, 0) <= get_internal_count(double_queue, 1)) {
                    merge_leaf_internal_node(double_queue);
                } else {
                    merge_internal_nodes(double_queue);
                }
            }
        }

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


char buffer[260];

static size_t print_codes(struct huffman_node *node, size_t buffer_pos) {
    size_t output_size = 0;
    if (node->left) {
        printf("code for internal node: %s (%zu)\n", buffer, node->total_count);
        buffer[buffer_pos] = '0';
        buffer[buffer_pos+1] = 0;
        output_size += print_codes(node->left, buffer_pos+1);
        buffer[buffer_pos] = '1';
        buffer[buffer_pos+1] = 0;
        output_size += print_codes(node->right, buffer_pos+1);
    } else {
        printf("code for %d '%c': %s (%zu)\n", node->character, node->character, buffer, node->total_count);
        output_size = buffer_pos * node->total_count;
    }
    return output_size;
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
        printf("char %d '%c': %zu\n", i, i, counts[i]);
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
    buffer[0] = 0;
    size_t reduced_size = print_codes(root, 0);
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
