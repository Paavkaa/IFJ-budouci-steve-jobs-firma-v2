/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpytlia00 - Adam Pytlik
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_H

#include "ast.h"
#include "lexer.h"
#include <stdbool.h>
#include <stddef.h>

/* Name of the N_IDENT that represents the Unit literal '()', no source
   identifier can carry it, so it is unambiguous for the later phases */
#define UNIT_LITERAL_NAME "()"

/* Lookahead capacity: the structural grammar decides on one token and on
   NEWLINE followed by ELSE, the spare slots are headroom for future rules */
#define LOOKAHEAD_CAP 4

/* Parser state: error code, normalized-token lookahead window and the
   indentation bookkeeping the grammar guards need */

/*
 * AI review:
 *    prompt: "Review this parser state, is a four-token lookahead enough,
 *    do the EOF newline flags cover every line ending, and is the indentation
 *    tracking for blocks closed by several DEDENTs?"
 */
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

    /* The first name standing where a type has to be, line 0 when none. Such
       a type is undefined (error 3), but parsing goes on so that a syntax
       error further on still takes precedence (#197) */
    Pos undefined_type;
} Parser;

/* Context switches of the expression parser for the contextual identifiers of
   the for-head, each stops only at a complete expression */
typedef struct
{
    bool stop_at_range_op; /* stops at contextual "to" / "until" */
    bool stop_at_by;       /* stops at contextual "by" */
    bool stop_at_if;       /* stops at a guard after the expression */
} ExprContext;

/*
Parses one complete program from the already initialized lexer
  Returns 0 on success, otherwise 1 (lexical), 2 (syntax), 3 (a name used
  as a type, which is no type of IFJ26), or 99 (internal)
  On success, *out owns the AST, on failure, *out is NULL
  On failure the shared AST arena is released as well, so any AST obtained
  from an earlier call is invalidated too
  The Unit literal has no node kind of its own, so it is represented as
  an N_IDENT named UNIT_LITERAL_NAME
*/
int parser_parse(Node** out);

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_H
