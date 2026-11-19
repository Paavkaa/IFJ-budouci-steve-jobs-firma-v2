/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpytlia00 - Adam Pytlik, xtmejvo00 - Vojtech Tmej
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_H

#include "ast.h"
#include "lexer.h"
#include <stdbool.h>
#include <stddef.h>

/* Name of the N_IDENT that represents the Unit literal, no source
   identifier can carry it, so it is unambiguous for the later phases */
#define UNIT_LITERAL_NAME "()"

/* Lookahead capacity; the structural grammar decides on one token and on
   NEWLINE followed by ELSE, the spare slots are headroom for future rules */
#define LOOKAHEAD_CAP 4

/* Parser state: error code, normalized-token lookahead window and the
   indentation bookkeeping the grammar guards need */
typedef struct
{
    int code; /* 0 = ok, 1 = lexical, 2 = syntax, 99 = internal */

    /* Circular lookahead buffer of normalized tokens */
    token_t buf[LOOKAHEAD_CAP];
    size_t head;
    size_t count;

    /* Lexer EOF line-normalization state */
    bool has_line_tokens;
    bool has_pending_raw;
    token_t pending_raw;

    /* Context-sensitive grammar guards */
    bool at_logical_line_start;
    bool last_consumed_dedent;
    int indent_depth;
} Parser;

/* Context switches of the expression parser for the contextual identifiers of
   the for-head, both stop only at a complete expression */
typedef struct
{
    bool stop_at_range_op; /* stops at contextual "to" / "until" */
    bool stop_at_by;       /* stops at contextual "by" */
    bool stop_at_if;       /* stops at a guard <guard> after the expression */
} ExprContext;

/* Shared token-stream and AST helpers (implemented in parser.c) */
void parser_set_error(Parser* p, int code);
void parser_free_token_payload(token_t* tok);
token_t parser_peek(Parser* p, size_t offset);
token_t parser_consume(Parser* p);
bool parser_expect(Parser* p, token_type_t expected, token_t* out_tok);
char* parser_take_arena_string(Parser* p, token_t* tok);
Node* parser_make_node(Parser* p, NodeKind kind, Pos pos);

/* Structural if-expression hook (implemented in parser.c) */
Node* parser_parse_if_expr(Parser* p);

/* Expression parser interface (implemented in parser_expr.c) */
bool parser_can_start_expr(token_type_t t);
Node* parser_parse_expr(Parser* p, ExprContext ctx);

/* Releases a Parser whose owner discards it (implemented in parser.c) */
void parser_release(Parser* p);

/* One-shot entry of the expression parser kept from the standalone version:
   reads exactly one expression from the current lexer position, returns its
   AST root and reports the outcome through parse_expr_status().
   TODO (#36): drop both once every caller goes through parser_parse(). */
int parse_expr_status(void);
Node* parse_expr(void);
Node* parse_expr(void);

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_H
