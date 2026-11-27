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

/**
 * @file
 * @brief Syntax tree of the translated program: node types plus the arena
 *        allocator the parser builds them from.
 *
 * The parser fills the tree in, semantic analysis annotates it and code
 * generation reads it; nobody between those phases frees a piece of it.
 *
 * Nodes come from ast_new(), names from ast_strdup(), both out of a private
 * arena. Nodes and names live in the arena, never free either individually -
 * the only way memory goes back is ast_release_all(). A caller handed a
 * Node* or a name therefore never owns it and must not free it.
 *
 * The hash table leans on that rule: ht_insert() stores AST name pointers
 * without copying them, which is safe precisely because the arena outlives
 * every table built during one translation.
 *
 * The shapes here mirror the LL grammar in docs/ll_grammar.md. Enumerator
 * comments name the extension a kind needs, the implemented set is in
 * docs/extensions.md.
 *
 * @see ht_insert
 * @see ast_release_all
 */

/** Types an annotation can name, plus one marker for "not known yet". */
typedef enum
{
    TY_INT,    /**< Int */
    TY_DOUBLE, /**< Double */
    TY_STRING, /**< String */
    TY_UNIT,   /**< Unit, the type of "no value" */
    TY_BOOL,   /**< Boolean, a full value type only with BOOLTHEN */
    TY_UNKNOWN /**< not an IFJ26 type: nothing written, nothing inferred */
} Type;

/** Range operator of a for-loop generator (the loop is CONTROL-only). */
typedef enum
{
    RANGE_TO,   /**< "to", both bounds included */
    RANGE_UNTIL /**< "until", the right bound excluded */
} RangeOp;

/** Source position of a node, for error messages. */
typedef struct
{
    int line, col; /**< where the construct starts */
} Pos;

typedef struct Node Node;

/**
 * @brief Intrusive singly-linked list of nodes, threaded through Node::next.
 *
 * head is the first node, tail the last one, so list_append() is O(1).
 * An empty list has a NULL head.
 */
typedef struct
{
    Node *head, *tail;
} List;

/**
 * @brief Node kinds, grouped the way the union arms in Node are grouped:
 *        top level, statements, expressions.
 */
typedef enum
{
    /** top level */
    N_PROGRAM,    /**< the whole program: its top-level nodes */
    N_FUNC_DEF,   /**< function definition, is_main marks @main */
    N_PARAM_LIST, /**< one parenthesized group of parameters */
    N_ARG_LIST,   /**< one parenthesized group of call arguments */
    N_PARAM,      /**< one parameter: name plus declared type */
    N_EXT_BLOCK,  /**< extension block, EXTKW only */
    N_EXT_METHOD, /**< extension method, EXTKW only */

    /** statements */
    N_VAR_DEF,     /**< val/var definition with initializer */
    N_ASSIGN,      /**< assignment to an existing var */
    N_CALL_STMT,   /**< call used as a statement */
    N_EXPR_STMT,   /**< expression statement, value discarded */
    N_RETURN_STMT, /**< return, value absent for a bare return */
    N_IF_STMT,     /**< if cond then body else body */
    N_WHILE_STMT,  /**< while cond do body */
    N_FOR_STMT,    /**< generator loop with guards, CONTROL only */
    N_BLOCK,       /**< indented block of statements */

    /** expressions */
    N_INT_LIT,    /**< integer literal */
    N_DOUBLE_LIT, /**< double literal */
    N_STRING_LIT, /**< string literal */
    N_BOOL_LIT,   /**< true or false literal, BOOLTHEN only */
    /** identifier use; the literal () of type Unit has no node of its own,
     * the parser writes it as N_IDENT with the name "()" (UNIT_LITERAL_NAME,
     * #153) */
    N_IDENT,
    N_BIN_OP,   /**< binary operator application */
    N_UNARY_OP, /**< unary operator, '!' needs BOOLTHEN */
    N_CALL,     /**< call as an expression, legal only with FUNEXP */
    N_MEMBER,   /**< dot member access, VALMEM; EXTKW calls too */
    N_IF_EXPR,  /**< if used as an expression, CONTROL only */
    N_CAST,     /**< explicit conversion, no grammar rule emits it yet */
    /** s"..." and s"""...""" (INTERPOLATEDS, Spec 5.6, p.13, #146) */
    N_INTERP
} NodeKind;

/**
 * @brief One syntax tree node: a tagged union keyed by kind.
 *
 * The anonymous union member matching kind is the only one valid to read;
 * the others still hold the zeroed allocation. The arms follow the groups
 * of NodeKind, and a part a construct may leave out (else branch, for-step,
 * a bare return's value) is NULL.
 *
 * Nodes and names live in the arena, never free either individually -
 * ast_new() carves a node out and only ast_release_all() gives the memory
 * back, so a node is never freed, only dropped along with the whole arena.
 * The hash table stores these names without copying them.
 *
 * @see ht_insert
 */
struct Node
{
    NodeKind kind;
    Pos pos;
    /** Type of an expression node (N_INT_LIT .. N_CAST) as resolved by
     * semantic analysis, TY_UNKNOWN until then; codegen picks instructions by
     * it. A statement that carries a value has one too: N_EXPR_STMT and
     * N_CALL_STMT, N_BLOCK, whose value is the result of the block
     * (Spec 2.3, p.6, rule 2), and N_VAR_DEF, which gets the type of the
     * variable it defines. The remaining statements and the top-level nodes
     * always stay TY_UNKNOWN, so never read it on those kinds. */
    Type type;
    Node* next; /**< List link, meaningful while the node is in a List */

    union
    {
        struct
        {
            List items;
        } program;
        struct
        {
            const char* name;
            List param_lists; /**< the paren groups, PARAMLISTS */
            Type ret_type;    /**< valid only with has_ret_type */
            bool has_ret_type;
            Node* body;
            bool is_main; /**< an @main annotation was seen */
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
            List param_lists; /**< the paren groups, PARAMLISTS */
            Type ret_type;    /**< valid only with has_ret_type */
            bool has_ret_type;
            Node* body;
        } ext_method;

        struct
        {
            bool is_var; /**< var rather than val, i.e. mutable */
            const char* name;
            Type ann_type; /**< valid only with has_annotation */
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
            List arg_lists; /**< the argument groups, PARAMLISTS */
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
            const char* name; /**< control variable */
            Node* from;
            RangeOp range;
            Node* to;
            Node* step;  /**< the "by" step, only after "to" */
            List guards; /**< the if-guards of the generator */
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
            List arg_lists; /**< the argument groups, PARAMLISTS */
        } call;
        struct
        {
            Node* receiver;
            const char* name;
            List arg_lists; /**< empty for a VALMEM member */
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

/**
 * @brief Allocates a zeroed node of its given kind at line:col.
 *
 * The new node has type TY_UNKNOWN.
 *
 * @param kind node kind, decides which union member is the valid one
 * @param line source line the construct starts on
 * @param col  source column the construct starts on
 * @return the new node, NULL if allocation fails
 */
Node* ast_new(NodeKind kind, int line, int col);

/**
 * @brief Frees every arena block and resets the allocator.
 *
 * Every Node*, every name from ast_strdup() and every List into the arena
 * goes dangling here, so nothing may still want the tree afterwards.
 *
 * A hash table holding AST names does not own them, but it does read them,
 * so it has to be released before this.
 *
 * @see ht_free, ht_insert
 */
void ast_release_all(void);

/**
 * @brief Appends node at the end of list, empty list gets both ends set.
 *
 * @param list list to append to
 * @param node node to append; its next link is overwritten, so a node can
 *             only ever sit in one list
 */
void list_append(List* list, Node* node);

/**
 * @brief Copies s into the arena and returns a copy.
 *
 * @param s string to copy, NULL passes straight through
 * @return the copy, NULL if allocation fails
 *
 * **beware:** a NULL return means either s was NULL or the allocation
 * failed, the two are not told apart.
 */
char* ast_strdup(const char* s);

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_AST_H
