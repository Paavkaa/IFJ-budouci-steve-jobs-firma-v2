/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpytlia00 - Adam Pytlik
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_AST_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_AST_H

#include "lexer.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum
{
    TY_INT,
    TY_DOUBLE,
    TY_STRING,
    TY_UNIT,
    TY_BOOL,
    TY_UNKNOWN
} Type;
typedef enum
{
    RANGE_TO,
    RANGE_UNTIL
} RangeOp;
typedef struct
{
    int line, col;
} Pos;

typedef struct Node Node;
typedef struct
{
    Node *head, *tail;
} List;

typedef enum
{
    /* top level */
    N_PROGRAM,
    N_FUNC_DEF,
    N_PARAM_LIST,
    N_ARG_LIST,
    N_PARAM,
    N_EXT_BLOCK,
    N_EXT_METHOD,

    /* statements */
    N_VAR_DEF,
    N_ASSIGN,
    N_CALL_STMT,
    N_EXPR_STMT,
    N_RETURN_STMT,
    N_IF_STMT,
    N_WHILE_STMT,
    N_FOR_STMT,
    N_BLOCK,

    /* expressions */
    N_INT_LIT,
    N_DOUBLE_LIT,
    N_STRING_LIT,
    N_BOOL_LIT,
    /* the literal () of type Unit has no node of its own, the parser writes
     * it as N_IDENT with the name "()" (UNIT_LITERAL_NAME, #153) */
    N_IDENT,
    N_BIN_OP,
    N_UNARY_OP,
    N_CALL,
    N_MEMBER,
    N_IF_EXPR,
    N_CAST,
    /* s"..." and s"""...""" (INTERPOLATEDS, Spec 5.6, p.13, #146) */
    N_INTERP
} NodeKind;

/* Nodes and names live in the arena, never free either individually */
struct Node
{
    NodeKind kind;
    Pos pos;
    /* Type of an expression node (N_INT_LIT .. N_CAST) as resolved by semantic
     * analysis, TY_UNKNOWN until then; codegen picks instructions by it.
     * A statement that carries a value has one too: N_EXPR_STMT and
     * N_CALL_STMT, N_BLOCK, whose value is the result of the block
     * (Spec 2.3, p.6, rule 2), and N_VAR_DEF, which gets the type of the
     * variable it defines. The remaining statements and the top-level nodes
     * always stay TY_UNKNOWN, so never read it on those kinds. */
    Type type;
    Node* next;

    union
    {
        struct
        {
            List items;
        } program;
        struct
        {
            const char* name;
            List param_lists;
            Type ret_type;
            bool has_ret_type;
            Node* body;
            bool is_main;
        } func_def;
        struct
        {
            List params;
        } param_list;
        struct
        {
            List args;
        } arg_list;
        struct
        {
            const char* name;
            Type type;
        } param;
        struct
        {
            Node* receiver;
            List methods;
        } ext_block;
        struct
        {
            const char* name;
            List param_lists;
            Type ret_type;
            bool has_ret_type;
            Node* body;
        } ext_method;

        struct
        {
            bool is_var;
            const char* name;
            Type ann_type;
            bool has_annotation;
            Node* init;
        } var_def;
        struct
        {
            const char* name;
            Node* value;
        } assign;
        struct
        {
            const char* name;
            List arg_lists;
        } call_stmt;
        struct
        {
            Node* expr;
        } expr_stmt;
        struct
        {
            Node* value;
        } return_stmt;
        struct
        {
            Node *cond, *then_body, *else_body;
        } if_stmt;
        struct
        {
            Node *cond, *body;
        } while_stmt;
        struct
        {
            const char* name;
            Node* from;
            RangeOp range;
            Node* to;
            Node* step;
            List guards;
            Node* body;
        } for_stmt;
        struct
        {
            List stmts;
        } block;

        struct
        {
            int64_t value;
        } int_lit;
        struct
        {
            double value;
        } double_lit;
        struct
        {
            const char* value;
        } string_lit;
        struct
        {
            bool value;
        } bool_lit;
        struct
        {
            const char* name;
        } ident;
        struct
        {
            token_type_t op;
            Node *lhs, *rhs;
        } bin_op;
        struct
        {
            token_type_t op;
            Node* operand;
        } unary_op;
        struct
        {
            const char* name;
            List arg_lists;
        } call;
        struct
        {
            Node* receiver;
            const char* name;
            List arg_lists;
        } member;
        struct
        {
            Node *cond, *then_body, *else_body;
        } if_expr;
        struct
        {
            Type from, to;
            Node* operand;
        } cast;
        /* The parts in source order: N_STRING_LIT for the text (decoded,
         * "$$" already '$', never empty), N_IDENT for $id and any expression
         * for ${...}. No parts at all is s"", the empty string. */
        struct
        {
            List parts;
        } interp;
    };
};

/* Allocates a zeroed node of its given kind with type TY_UNKNOWN, NULL if
 * allocation fails */
Node* ast_new(NodeKind kind, int line, int col);
/* Frees every arena block and resets the allocator */
void ast_release_all(void);
/* Appends node, empty list gets both ends set */
void list_append(List* list, Node* node);
/* Copies s into the arena and returns a copy, NULL if allocation fails */
char* ast_strdup(const char* s);

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_AST_H
