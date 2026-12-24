#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

#include "../lib/io.h"

#define READ_BUFFER_LENGTH 1024*1024
// unsigned char read_buffer[READ_BUFFER_LENGTH];

size_t counts[256] = {0};

struct huffman_node {
    unsigned char character;
    size_t total_count;
    struct huffman_node* left;
    struct huffman_node* right;
};

char buffer[260];

struct huffman_node_queue {
    struct huffman_node nodes[256];
    size_t n;
    size_t offset;
};

struct huffman_node * add_to_queue(struct huffman_node_queue *queue) {
    return &(queue->nodes[queue->offset + queue->n++]);
}
struct huffman_node * pop(struct huffman_node_queue *queue) {
    queue->n--;
    return &(queue->nodes[queue->offset++]);
}

struct huffman_node * get(struct huffman_node_queue *queue, size_t i) {
    return &(queue->nodes[queue->offset + i]);
}

size_t get_count(struct huffman_node_queue *queue, size_t i) {
    return queue->nodes[queue->offset + i].total_count;
}

void print_leaves_queue(struct huffman_node_queue *queue) {
    printf("queue %p (offset %zu), %zu elements\n", queue, queue->offset, queue->n);
    for(size_t i = 0; i < queue->n; i++) {
        printf("position %zu: %d '%c', %zu\n", i, queue->nodes[queue->offset + i].character, queue->nodes[queue->offset + i].character, queue->nodes[queue->offset + i].total_count);
    }
}

void print_internal_queue(struct huffman_node_queue *queue) {
    printf("queue %p (offset %zu), %zu elements\n", queue, queue->offset, queue->n);
    for(size_t i = 0; i < queue->n; i++) {
        printf("position %zu: %zu\n", i, queue->nodes[queue->offset + i].total_count);
    }
}

struct huffman_double_queue {
    struct huffman_node_queue leaves;
    struct huffman_node_queue internal;
};

void add_internal_node(struct huffman_double_queue *double_queue, struct huffman_node *leaf1, struct huffman_node *leaf2) {
    struct huffman_node *parent = add_to_queue(&(double_queue->internal));
    parent->total_count = leaf1->total_count + leaf2->total_count;
    parent->left = leaf1;
    parent->right = leaf2;
}

void merge_leaves(struct huffman_double_queue *double_queue) {
    struct huffman_node *leaf1 = pop(&(double_queue->leaves));
    struct huffman_node *leaf2 = pop(&(double_queue->leaves));
    add_internal_node(double_queue, leaf1, leaf2);
}

void merge_internal_nodes(struct huffman_double_queue *double_queue) {
    struct huffman_node *child1 = pop(&(double_queue->internal));
    struct huffman_node *child2 = pop(&(double_queue->internal));
    add_internal_node(double_queue, child1, child2);
}

void merge_leaf_internal_node(struct huffman_double_queue *double_queue) {
    struct huffman_node *child1 = pop(&(double_queue->leaves));
    struct huffman_node *child2 = pop(&(double_queue->internal));
    if (child1->total_count < child2->total_count) {
        add_internal_node(double_queue, child1, child2);
    } else {
        add_internal_node(double_queue, child2, child1);
    }
}

struct huffman_node * recursive_merge(struct huffman_double_queue *double_queue) {
    printf("First merge\n");
    merge_leaves(double_queue);
    print_leaves_queue(&(double_queue->leaves));
    print_internal_queue(&(double_queue->internal));
    size_t iter = 1;
    while (double_queue->leaves.n) {
        if (double_queue->leaves.n == 1) {
            merge_leaf_internal_node(double_queue);
        } else if (double_queue->internal.n == 1) {
            if (get_count(&(double_queue->leaves), 1) < get_count(&(double_queue->internal), 0)) {
                merge_leaves(double_queue);
            } else {
                merge_leaf_internal_node(double_queue);
            }
        } else {
            if (get_count(&(double_queue->leaves), 0) < get_count(&(double_queue->internal), 0)) {
                if (get_count(&(double_queue->leaves), 1) < get_count(&(double_queue->internal), 0)) {
                    merge_leaves(double_queue);
                } else {
                    merge_leaf_internal_node(double_queue);
                }
            } else {
                if (get_count(&(double_queue->leaves), 0) < get_count(&(double_queue->internal), 1)) {
                    merge_leaf_internal_node(double_queue);
                } else {
                    merge_internal_nodes(double_queue);
                }
            }
        }
        printf("Iteration %zu\n", iter++);
        print_leaves_queue(&(double_queue->leaves));
        print_internal_queue(&(double_queue->internal));
    }
    while (double_queue->internal.n > 1) {
        merge_internal_nodes(double_queue);
        printf("Iteration %zu\n", iter++);
        print_leaves_queue(&(double_queue->leaves));
        print_internal_queue(&(double_queue->internal));
    }
    return get(&(double_queue->internal), 0);
}

bool count_byte_occurrences(ssize_t n_bytes, const unsigned char *read_buffer) {
        for (ssize_t i = 0; i < n_bytes; i++) {
            counts[read_buffer[i]]++;
        }
    return true;
}

size_t print_codes(struct huffman_node *node, size_t buffer_pos) {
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

int cmp(const void *a, const void *b) {
    const struct huffman_node *aa = (const struct huffman_node *)a;
    const struct huffman_node *bb = (const struct huffman_node *)b;
    if (aa->total_count < bb->total_count) return -1;
    if (aa->total_count > bb->total_count) return  1;
    if (aa->character < bb->character) return -1;
    if (aa->character > bb->character) return 1;
    return 0;
}


int main(int argc, char *argv[]) {

    if (argc > 2) {
        fprintf(stderr, "Usage: %s <input_text>\n", argv[0]);
        return 1;
    }

    ssize_t input_size = 0;
    if (argc == 2) {
        int fd = open(argv[1], O_RDONLY);
        input_size = read_file(fd, READ_BUFFER_LENGTH, count_byte_occurrences);
        close(fd);
    } else {
        input_size = read_file(STDIN_FILENO, READ_BUFFER_LENGTH, count_byte_occurrences);
    }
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
    print_leaves_queue(&(double_queue.leaves));
    qsort(&(double_queue.leaves), double_queue.leaves.n, sizeof(struct huffman_node), cmp);
    printf("After sorting\n");
    print_leaves_queue(&(double_queue.leaves));

    struct huffman_node *root = recursive_merge(&double_queue);
    buffer[0] = 0;
    size_t reduced_size = print_codes(root, 0);
    size_t reduced_size_bytes = reduced_size >> 3;
    double gain = 100.0 * (double)((size_t) input_size - reduced_size_bytes) / (double)input_size;
    printf("%zd input bytes, %zu output bits, %zu output bytes, %.2g%% reduction\n", input_size, reduced_size, reduced_size_bytes, gain);
    return 0;
}
