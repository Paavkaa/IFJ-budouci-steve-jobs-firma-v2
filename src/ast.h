#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_AST_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_AST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "lexer.h"

typedef enum { TY_INT, TY_DOUBLE, TY_STRING, TY_UNIT, TY_BOOL, TY_UNKNOWN } Type;
typedef enum { RANGE_TO, RANGE_UNTIL } RangeOp;
typedef struct { int line, col; } Pos;

typedef struct Node Node;
typedef struct { Node *head, *tail; } List;

typedef enum {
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
    N_IDENT,
    N_BIN_OP,
    N_UNARY_OP,
    N_CALL,
    N_MEMBER,
    N_IF_EXPR,
    N_CAST
} NodeKind;

/* Ownership contract: every node and every string stored in one is allocated
   from a single arena. ast_release_all() frees the whole arena once, when
   compilation ends; there is no per-node free. Callers must pass strings the
   arena owns. */

struct Node {
    NodeKind kind;
    Pos pos;
    Node *next;

    union {
        struct { List items; } program; /* N_PROGRAM */
        struct { const char *name; List param_lists; 
            Type ret_type; bool has_ret_type;
            Node *body; bool is_main; } func_def; /* N_FUNC_DEF */
        struct { List params; } param_list; /* N_PARAM_LIST */
        struct { List args; } arg_list; /* N_ARG_LIST */
        struct { const char *name; Type type; } param; /* N_PARAM */
        struct { Node *receiver; List methods; } ext_block; /* N_EXT_BLOCK */
        struct { const char *name; List param_lists;
            Type ret_type; bool has_ret_type;
            Node *body; } ext_method; /* N_EXT_METHOD */

        struct { bool is_var; const char *name; Type ann_type;
            bool has_annotation; Node *init; } var_def; /* N_VAR_DEF */
        struct { const char *name; Node *value; } assign; /* N_ASSIGN */
        struct { const char *name; List arg_lists; } call_stmt; /* N_CALL_STMT */
        struct { Node *expr; } expr_stmt; /* N_EXPR_STMT */
        struct { Node *value; } return_stmt; /* N_RETURN_STMT */
        struct { Node *cond, *then_body, *else_body; } if_stmt; /* N_IF_STMT */
        struct { Node *cond, *body; } while_stmt; /* N_WHILE_STMT */
        struct { const char *name; Node *from; RangeOp range; Node *to;
            Node *step; List guards; Node *body; } for_stmt; /* N_FOR_STMT */
        struct { List stmts; } block; /* N_BLOCK */

        struct { int64_t value; } int_lit; /* N_INT_LIT */
        struct { double value; } double_lit; /* N_DOUBLE_LIT */
        struct { const char *value; } string_lit; /* N_STRING_LIT */
        struct { bool value; } bool_lit; /* N_BOOL_LIT */
        struct { const char *name; } ident; /* N_IDENT */
        struct { token_type_t op; Node *lhs, *rhs; } bin_op; /* N_BIN_OP */
        struct { token_type_t op; Node *operand; } unary_op; /* N_UNARY_OP */
        struct { const char *name; List arg_lists; } call; /* N_CALL */
        struct { Node *receiver; const char *name; List arg_lists; } member; /* N_MEMBER */
        struct { Node *cond, *then_body, *else_body; } if_expr; /* N_IF_EXPR */
        struct { Type from, to; Node *operand; } cast; /* N_CAST */
        
    };
};

Node *ast_new(NodeKind kind, int line, int col);
void  ast_release_all(void);
void  list_append(List *list, Node *node);

#endif //IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_AST_H