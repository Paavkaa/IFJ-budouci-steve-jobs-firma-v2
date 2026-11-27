/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpytlia00 - Adam Pytlik
*/

#include "ast.h"
#include <stdlib.h>
#include <string.h>

/**
 * @file
 * @brief Arena allocator behind the AST module: bump allocation over a chain
 *        of calloc'd blocks, released in one go by ast_release_all().
 *
 * The public functions are documented at their declarations in ast.h; this
 * file only adds the one allocator they all share.
 */

#define BLOCK 4096

/** One arena block: cap usable bytes in data, chained to the older block. */
typedef struct Block
{
    struct Block* prev;   /**< older block, NULL at the end of the chain */
    size_t cap;           /**< size of data */
    unsigned char data[]; /**< the bump area */
} Block;

/**
 * Blocks chain through prev, cur is the newest and used is its fill level
 */
static Block* cur;
static size_t used;

/**
 * @brief Allocates n bytes from the current arena block, rounded up for
 *        alignment.
 *
 * Starts a new zeroed block when the current one is full or if n is too
 * large.
 *
 * @param n bytes to carve out of the arena
 * @return pointer into the arena, NULL if allocation fails
 *
 * **beware:** a block already passed is never reused, so an allocation that
 * does not fit abandons whatever is left of the current block; blocks of
 * exactly n bytes serve one oversized allocation only.
 */
static void* arena_alloc(size_t n)
{
    const size_t align = _Alignof(max_align_t);

    n = ((n + align - 1) / align) * align;
    size_t cap = BLOCK;
    if (n > BLOCK)
    {
        cap = n;
    }

    if (cur == NULL || used + n > cur->cap)
    {
        Block* b = calloc(1, sizeof(Block) + cap);
        if (b == NULL)
            return NULL;
        b->prev = cur;
        cur = b;
        b->cap = cap;
        used = 0;
    }

    void* p = cur->data + used;
    used = used + n;
    return p;
}

Node* ast_new(NodeKind kind, int line, int col)
{
    Node* n = arena_alloc(sizeof(Node));
    if (!n)
        return NULL;
    n->kind = kind;
    n->pos.line = line;
    n->pos.col = col;
    n->type = TY_UNKNOWN;
    return n;
}

void ast_release_all(void)
{
    while (cur != NULL)
    {
        Block* prev = cur->prev;
        free(cur);
        cur = prev;
    }
    used = 0;
}

void list_append(List* list, Node* node)
{
    if (list->head == NULL)
    {
        list->head = node;
        list->tail = node;
        return;
    }
    list->tail->next = node;
    list->tail = node;
}

char* ast_strdup(const char* s)
{
    if (s == NULL)
        return NULL;
    size_t n = strlen(s) + 1;
    char* p = arena_alloc(n);
    if (p != NULL)
        memcpy(p, s, n);
    return p;
}
