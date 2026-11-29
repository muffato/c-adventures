#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>


#define READ_BUFFER_LENGTH 1024*1024
unsigned char read_buffer[READ_BUFFER_LENGTH];

size_t counts[256] = {0};

struct huffman_node {
    unsigned char character;
    size_t total_count;
    struct huffman_node* left;
    struct huffman_node* right;
};

struct huffman_node nodes[511] = {0};

char buffer[260];

ssize_t read_file(int fd) {
    ssize_t input_size = 0;
    ssize_t n_bytes;
    while ((n_bytes = read(fd, read_buffer, READ_BUFFER_LENGTH)) > 0) {
        input_size += n_bytes;
        for (ssize_t i = 0; i < n_bytes; i++) {
            counts[read_buffer[i]]++;
        }
    }
    printf("%zd input chars\n", input_size);
    return input_size;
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
        input_size = read_file(fd);
        close(fd);
    } else {
        input_size = read_file(STDIN_FILENO);
    }
    if (!input_size) return 0;

    size_t n_leaves = 0;
    for(unsigned short i = 0; i < 256; i++) {
        if (counts[i] == 0) continue;
        printf("char %d '%c': %zu\n", i, i, counts[i]);
        nodes[n_leaves].character = (unsigned char) i;
        nodes[n_leaves].total_count = counts[i];
        n_leaves++;
    }
    printf("%zu different chars\n", n_leaves);

    qsort(nodes, n_leaves, sizeof(nodes[0]), cmp);
    for(unsigned short i = 0; i < n_leaves; i++) {
        printf("char freq %d: %d '%c' (%zu)\n", i+1, nodes[i].character, nodes[i].character, nodes[i].total_count);
    }

    size_t first_index = 0;
    while (n_leaves >= 2) {
        struct huffman_node *a = &nodes[first_index];
        struct huffman_node *b = &nodes[first_index+1];
        struct huffman_node *n = &nodes[first_index+n_leaves];
        n->total_count = a->total_count + b->total_count;
        if (a->total_count > b->total_count) {
            n->left = a;
            n->right = b;
        } else {
            n->left = b;
            n->right = a;
        }
        n_leaves -= 1;
        first_index += 2;
        qsort(&nodes[first_index], n_leaves, sizeof(nodes[0]), cmp);
    }
    struct huffman_node *root = &nodes[first_index+n_leaves-1];
    buffer[0] = 0;
    size_t reduced_size = print_codes(root, 0);
    size_t reduced_size_bytes = reduced_size >> 3;
    double gain = 100.0 * (double)((size_t) input_size - reduced_size_bytes) / (double)input_size;
    printf("%zd input bytes, %zu output bits, %zu output bytes, %.2g%% reduction\n", input_size, reduced_size, reduced_size_bytes, gain);
    return 0;
}
