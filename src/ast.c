#include <stdlib.h>
#include <string.h>
#include "ast.h"

#define BLOCK 4096

typedef struct Block {
    struct Block *prev;
    unsigned char data[];
} Block;

static Block *cur;
static size_t used;

static void *arena_alloc(size_t n) {
    const size_t align = sizeof(max_align_t);

    n = ((n + align - 1) / align) * align; /* callers may pass different sizes */
    size_t cap = BLOCK;
    if (n > BLOCK) {
        cap = n;
    }

    if (cur == NULL || used + n > cap) {
        Block *b = calloc(1, sizeof(Block) + cap);
        if (b == NULL) return NULL;
        b->prev = cur;
        cur = b;
        used = 0;
    }

    void *p = cur->data + used;
    used = used + n;
    return p;
}

Node *ast_new(NodeKind kind, int line, int col) {
    Node *n = arena_alloc(sizeof(Node));
    if (!n) return NULL;
    n->kind = kind;
    n->pos.line = line;
    n->pos.col = col;
    return n;
}

void ast_release_all(void) {
    while (cur != NULL) {
        Block *prev = cur->prev;
        free(cur);
        cur = prev;
    }
    used = 0;
}

void list_append(List *list, Node *node) {
    if (list->head == NULL) {
        list->head = node;
        list->tail = node;
        return;
    }
    list->tail->next = node;
    list->tail = node;
}