/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: Vojtech Tmej xtmejvo00
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_INTERNAL_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_INTERNAL_H
#include <stddef.h>
#include "ast.h"

typedef enum
{
    IT_TERM,
    IT_NONTERM,
    IT_MARK
} item_kind_t;

typedef enum
{
    SYM_UPLUS, SYM_UMINUS,
    SYM_MUL, SYM_DIV,
    SYM_PLUS, SYM_MINUS,
    SYM_LT, SYM_LEQ, SYM_GT, SYM_GEQ,
    SYM_EQ, SYM_NEQ,
    SYM_LPAR, SYM_RPAR,
    SYM_ID,
    SYM_DOLLAR,
    SYM_COUNT
} sym_t;

typedef struct
{
    item_kind_t kind;
    sym_t sym;
    token_t token;
    Node *node;
} item_t;

typedef struct
{
    item_t *items;
    size_t cap;
    size_t len;
} stack_t;

typedef struct
{
    item_kind_t kind;
    sym_t sym;
} rsym_t;

typedef struct
{
    int number;
    size_t len;
    rsym_t rhs[3];
} rule_t;

#endif //IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_INTERNAL_H
