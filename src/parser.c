/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpytlia00 - Adam Pytlik
*/

#include "parser.h"
#include "parser_expr.h"

#include <stdlib.h>
#include <string.h>

/* Releases the lexer-owned string of an identifier or string token */
void parser_free_token_payload(token_t* tok)
{
    if (tok == NULL)
        return;
    if ((tok->type == TOKEN_ID || tok->type == TOKEN_STRING_LIT) &&
        tok->attr.str != NULL)
    {
        free(tok->attr.str);
        tok->attr.str = NULL;
    }
}

/* Frees every payload still owned by the lookahead window */
static void parser_cleanup(Parser* p)
{
    while (p->count > 0)
    {
        parser_free_token_payload(&p->buf[p->head]);
        p->head = (p->head + 1) % LOOKAHEAD_CAP;
        p->count--;
    }
    if (p->has_pending_raw)
    {
        parser_free_token_payload(&p->pending_raw);
        p->has_pending_raw = false;
    }
}

/* Releases a Parser its owner discards, including buffered token strings */
void parser_release(Parser* p)
{
    parser_cleanup(p);
}

/* Records the first error, later codes never overwrite it */
void parser_set_error(Parser* p, int code)
{
    if (p->code == 0)
        p->code = code;
}

/*
Fetches the next token through the EOF logical-line normalizer:
Synthesizes TOKEN_NEWLINE before pending TOKEN_DEDENT or TOKEN_EOF when the
current logical line has content tokens and has not yet ended with NEWLINE.
 Never duplicates an existing TOKEN_NEWLINE.
*/

/*
 * AI review:
 *    prompt: "Review this token-stream wrapper, is the newline synthesized in
 *    exactly the right cases, can it ever emit two in a row, and does the
 *    pending-raw mechanism cover several DEDENTs at one position?"
 */
static bool next_normalized_token(Parser* p, token_t* out)
{
    token_t raw;
    if (p->has_pending_raw)
    {
        raw = p->pending_raw;
        p->has_pending_raw = false;
    }
    else
    {
        raw = lexer_next_token();
        lexer_status_t status = lexer_status();
        if (status.code != 0)
        {
            parser_set_error(p, status.code);
            return false;
        }
    }

    if (raw.type == TOKEN_DEDENT || raw.type == TOKEN_EOF)
    {
        if (p->has_line_tokens)
        {
            p->pending_raw = raw;
            p->has_pending_raw = true;
            p->has_line_tokens = false;

            out->type = TOKEN_NEWLINE;
            memset(&out->attr, 0, sizeof(out->attr));
            out->line = raw.line;
            out->col = raw.col;
            return true;
        }
        *out = raw;
        return true;
    }

    if (raw.type == TOKEN_NEWLINE || raw.type == TOKEN_INDENT)
    {
        p->has_line_tokens = false;
    }
    else
    {
        p->has_line_tokens = true;
    }

    *out = raw;
    return true;
}

/* Normalizes tokens until the window holds offsets 0..needed */
static bool fill_lookahead(Parser* p, size_t needed)
{
    while (p->count <= needed)
    {
        if (p->code != 0)
            return false;
        token_t tok;
        if (!next_normalized_token(p, &tok))
            return false;
        size_t idx = (p->head + p->count) % LOOKAHEAD_CAP;
        p->buf[idx] = tok;
        p->count++;
    }
    return true;
}

/* Returns the token at offset without consuming it, EOF once out of input */
token_t parser_peek(Parser* p, size_t offset)
{
    if (!fill_lookahead(p, offset))
    {
        token_t eof = {0};
        eof.type = TOKEN_EOF;
        return eof;
    }
    size_t idx = (p->head + offset) % LOOKAHEAD_CAP;
    return p->buf[idx];
}

/* Removes the first token from the window and tracks indentation state */
token_t parser_consume(Parser* p)
{
    token_t tok = parser_peek(p, 0);
    if (p->count > 0)
    {
        p->head = (p->head + 1) % LOOKAHEAD_CAP;
        p->count--;
    }

    if (tok.type == TOKEN_INDENT)
    {
        p->indent_depth++;
        p->at_logical_line_start = true;
        p->last_consumed_dedent = false;
    }
    else if (tok.type == TOKEN_DEDENT)
    {
        if (p->indent_depth > 0)
            p->indent_depth--;
        p->at_logical_line_start = true;
        p->last_consumed_dedent = true;
    }
    else if (tok.type == TOKEN_NEWLINE)
    {
        p->at_logical_line_start = true;
        p->last_consumed_dedent = false;
    }
    else
    {
        p->at_logical_line_start = false;
        p->last_consumed_dedent = false;
    }

    return tok;
}

/* Consumes the next token if it has the expected type, else sets error 2 */
bool parser_expect(Parser* p, token_type_t expected, token_t* out_tok)
{
    token_t tok = parser_peek(p, 0);
    if (p->code != 0)
        return false;
    if (tok.type != expected)
    {
        parser_set_error(p, 2);
        return false;
    }
    tok = parser_consume(p);
    if (out_tok != NULL)
    {
        *out_tok = tok;
    }
    else
    {
        parser_free_token_payload(&tok);
    }
    return true;
}

/* Copies a token string into the AST arena and frees the token copy */
char* parser_take_arena_string(Parser* p, token_t* tok)
{
    char* copy = ast_strdup(tok->attr.str);
    parser_free_token_payload(tok);
    if (copy == NULL)
    {
        parser_set_error(p, 99);
        return NULL;
    }
    return copy;
}

/* Allocates one zeroed AST node, allocation failure is internal error 99 */
Node* parser_make_node(Parser* p, NodeKind kind, Pos pos)
{
    Node* n = ast_new(kind, pos.line, pos.col);
    if (n == NULL)
    {
        parser_set_error(p, 99);
        return NULL;
    }
    return n;
}

/* Forward declarations */
static Node* parse_block(Parser* p);
static bool parse_stmt_list(Parser* p, List* stmts);
static Node* parse_stmt(Parser* p);
static Node* parse_inline_stmt(Parser* p);
static Node* parse_if_construct(Parser* p, bool expr_context);

/* True for the five type keywords of rules 28-32 */
static bool is_type_token(token_type_t t)
{
    return t == TOKEN_INT || t == TOKEN_DOUBLE || t == TOKEN_STRING ||
           t == TOKEN_UNIT || t == TOKEN_BOOLEAN;
}

/* Maps an already accepted type keyword to its Type value */
static Type token_to_type(token_type_t t)
{
    switch (t)
    {
    case TOKEN_INT:
        return TY_INT;
    case TOKEN_DOUBLE:
        return TY_DOUBLE;
    case TOKEN_STRING:
        return TY_STRING;
    case TOKEN_UNIT:
        return TY_UNIT;
    case TOKEN_BOOLEAN:
        return TY_BOOL;
    default:
        return TY_UNKNOWN;
    }
}

/* True when the token can open a statement, so a stmt_list may continue */
static bool can_start_stmt(token_type_t t)
{
    if (parser_can_start_expr(t))
        return true;
    switch (t)
    {
    case TOKEN_VAL:
    case TOKEN_VAR:
    case TOKEN_RETURN:
    case TOKEN_WHILE:
    case TOKEN_FOR:
        return true;
    default:
        return false;
    }
}

/* Rules 28-32: <type> */
static Type parse_type(Parser* p)
{
    token_t tok = parser_peek(p, 0);
    if (p->code != 0)
        return TY_UNKNOWN;

    if (tok.type == TOKEN_ID)
    {
        /* a name is no type of IFJ26, so the type is undefined, error 3
           (Spec 6, p.17); parse_program reports it at the end (#197) */
        if (p->undefined_type.line == 0)
            p->undefined_type = (Pos){tok.line, tok.col};
        token_t name = parser_consume(p);
        parser_free_token_payload(&name);
        return TY_UNKNOWN;
    }
    if (!is_type_token(tok.type))
    {
        parser_set_error(p, 2);
        return TY_UNKNOWN;
    }
    parser_consume(p);
    return token_to_type(tok.type);
}

/* Rule 21: <param> -> TOKEN_ID TOKEN_COLON <type> */
static Node* parse_param(Parser* p)
{
    token_t id_tok;
    if (!parser_expect(p, TOKEN_ID, &id_tok))
        return NULL;
    Pos pos = {id_tok.line, id_tok.col};
    char* name = parser_take_arena_string(p, &id_tok);
    if (name == NULL)
        return NULL;

    if (!parser_expect(p, TOKEN_COLON, NULL))
        return NULL;

    Type ty = parse_type(p);
    if (p->code != 0)
        return NULL;

    Node* param = parser_make_node(p, N_PARAM, pos);
    if (param == NULL)
        return NULL;
    param->param.name = name;
    param->param.type = ty;
    return param;
}

/* Rules 18-25: <paren_group> */
static Node* parse_paren_group(Parser* p)
{
    token_t lpar;
    if (!parser_expect(p, TOKEN_LPAR, &lpar))
        return NULL;

    Pos pos = {lpar.line, lpar.col};
    Node* plist = parser_make_node(p, N_PARAM_LIST, pos);
    if (plist == NULL)
        return NULL;

    if (parser_peek(p, 0).type != TOKEN_RPAR)
    {
        Node* first = parse_param(p);
        if (first == NULL)
            return NULL;
        list_append(&plist->param_list.params, first);

        while (parser_peek(p, 0).type == TOKEN_COMMA)
        {
            token_t comma = parser_consume(p);
            if (parser_peek(p, 0).type == TOKEN_RPAR)
            {
                if (comma.line >= parser_peek(p, 0).line)
                {
                    parser_set_error(p, 2);
                    return NULL;
                }
                break;
            }
            Node* next_param = parse_param(p);
            if (next_param == NULL)
                return NULL;
            list_append(&plist->param_list.params, next_param);
        }
    }

    if (!parser_expect(p, TOKEN_RPAR, NULL))
        return NULL;
    return plist;
}

/* Rule 36: <block> -> TOKEN_INDENT <stmt_list> TOKEN_DEDENT */
static Node* parse_block(Parser* p)
{
    token_t ind;
    if (!parser_expect(p, TOKEN_INDENT, &ind))
        return NULL;

    Pos pos = {ind.line, ind.col};
    Node* blk = parser_make_node(p, N_BLOCK, pos);
    if (blk == NULL)
        return NULL;

    if (!parse_stmt_list(p, &blk->block.stmts))
        return NULL;

    if (!parser_expect(p, TOKEN_DEDENT, NULL))
        return NULL;
    return blk;
}

/* Rules 71-72: <branch_body> (statement context) */
static Node* parse_stmt_branch_body(Parser* p)
{
    if (parser_peek(p, 0).type == TOKEN_NEWLINE)
    {
        parser_consume(p);
        return parse_block(p);
    }
    return parse_inline_stmt(p);
}

/* Branch body in expression-required if context (inline <expr> or <block>) */
static Node* parse_expr_branch_body(Parser* p)
{
    if (parser_peek(p, 0).type == TOKEN_NEWLINE)
    {
        parser_consume(p);
        return parse_block(p);
    }
    ExprContext ctx = {false, false, false};
    return parser_parse_expr(p, ctx);
}

/*
Checks what follows a 'then' or 'else' on header_line. Inside parentheses the
lexer turns a line end into a blank, so a branch that goes on on a later line
without a TOKEN_NEWLINE is a block opened inside parentheses, which is a syntax
error 2 (Specifikace 1.2). Outside parentheses such a token always comes after
a TOKEN_NEWLINE, so the check never rejects a valid program there.
*/
static bool branch_starts_on_header_line(Parser* p, int header_line)
{
    token_t next = parser_peek(p, 0);
    if (next.type != TOKEN_NEWLINE && next.line != header_line)
    {
        parser_set_error(p, 2);
        return false;
    }
    return true;
}

/*
Rules 60-66 and structural if-expression delegation:
Shared parser for 'if <expr> then <branch_body> <else_part>'.
 expr_context == true  - the if is an operand of an expression: N_IF_EXPR,
                         and a final 'else' is required across the whole chain.
 expr_context == false - the if is a statement: N_IF_STMT, 'else' optional.
*/

/*
*   AI refactor:
*   prompt: "Structure a shared recursive-descent function for both
*   if-statements and if-expressions, handling mandatory else in
*   expression context, indentation matching, and else-if chaining."
 */
static Node* parse_if_construct(Parser* p, bool expr_context)
{
    token_t if_tok;
    int if_indent = p->indent_depth;
    if (!parser_expect(p, TOKEN_IF, &if_tok))
        return NULL;

    Pos pos = {if_tok.line, if_tok.col};
    ExprContext cond_ctx = {false, false, false};
    Node* cond = parser_parse_expr(p, cond_ctx);
    if (cond == NULL)
        return NULL;

    token_t then_tok;
    if (!parser_expect(p, TOKEN_THEN, &then_tok))
        return NULL;
    if (!branch_starts_on_header_line(p, then_tok.line))
        return NULL;

    Node* then_body =
        expr_context ? parse_expr_branch_body(p) : parse_stmt_branch_body(p);
    if (then_body == NULL)
        return NULL;

    bool has_else = false;
    token_t else_tok;

    if (parser_peek(p, 0).type == TOKEN_ELSE)
    {
        if (p->at_logical_line_start && p->indent_depth != if_indent)
        {
            parser_set_error(p, 2);
            return NULL;
        }
        else_tok = parser_consume(p);
        has_else = true;
    }
    else if (parser_peek(p, 0).type == TOKEN_NEWLINE &&
             parser_peek(p, 1).type == TOKEN_ELSE)
    {
        parser_consume(
            p); /* consumes TOKEN_NEWLINE, now at_logical_line_start == true */
        if (p->indent_depth != if_indent)
        {
            parser_set_error(p, 2);
            return NULL;
        }
        else_tok = parser_consume(p); /* consumes TOKEN_ELSE */
        has_else = true;
    }

    Node* else_body = NULL;
    if (has_else)
    {
        if (!branch_starts_on_header_line(p, else_tok.line))
            return NULL;

        if (parser_peek(p, 0).type == TOKEN_IF)
        {
            /* Rule 66 priority: else if continues the conditional chain */
            else_body = parse_if_construct(p, expr_context);
            if (else_body == NULL)
                return NULL;
        }
        else
        {
            /* Rule 65: <branch_body> */
            else_body = expr_context ? parse_expr_branch_body(p)
                                     : parse_stmt_branch_body(p);
            if (else_body == NULL)
                return NULL;
        }
    }
    else if (expr_context)
    {
        /* An if used as a value must have an else */
        parser_set_error(p, 2);
        return NULL;
    }

    /*
    The node kind follows the context and nothing else. An if that is an
    operand of an expression is parsed with expr_context == true and becomes
    N_IF_EXPR, every other if is a statement and becomes N_IF_STMT.
    */
    if (expr_context)
    {
        Node* node = parser_make_node(p, N_IF_EXPR, pos);
        if (node == NULL)
            return NULL;
        node->if_expr.cond = cond;
        node->if_expr.then_body = then_body;
        node->if_expr.else_body = else_body;
        return node;
    }

    Node* node = parser_make_node(p, N_IF_STMT, pos);
    if (node == NULL)
        return NULL;
    node->if_stmt.cond = cond;
    node->if_stmt.then_body = then_body;
    node->if_stmt.else_body = else_body;
    return node;
}

/* Entry point of the expression parser for a structural if used as a value */
Node* parser_parse_if_expr(Parser* p)
{
    return parse_if_construct(p, true);
}

/* Rules 54-58: <var_def> */
static Node* parse_var_def(Parser* p)
{
    token_t kw = parser_peek(p, 0);
    bool is_var = (kw.type == TOKEN_VAR);
    if (kw.type != TOKEN_VAL && kw.type != TOKEN_VAR)
    {
        parser_set_error(p, 2);
        return NULL;
    }
    kw = parser_consume(p);
    Pos pos = {kw.line, kw.col};

    token_t id_tok;
    if (!parser_expect(p, TOKEN_ID, &id_tok))
        return NULL;
    char* name = parser_take_arena_string(p, &id_tok);
    if (name == NULL)
        return NULL;

    bool has_ann = false;
    Type ann_type = TY_UNKNOWN;
    if (parser_peek(p, 0).type == TOKEN_COLON)
    {
        parser_consume(p);
        ann_type = parse_type(p);
        if (p->code != 0)
            return NULL;
        has_ann = true;
    }

    if (!parser_expect(p, TOKEN_ASSIGN, NULL))
        return NULL;

    ExprContext init_ctx = {false, false, false};
    Node* init = parser_parse_expr(p, init_ctx);
    if (init == NULL)
        return NULL;

    Node* vdef = parser_make_node(p, N_VAR_DEF, pos);
    if (vdef == NULL)
        return NULL;
    vdef->var_def.is_var = is_var;
    vdef->var_def.name = name;
    vdef->var_def.ann_type = ann_type;
    vdef->var_def.has_annotation = has_ann;
    vdef->var_def.init = init;
    return vdef;
}

/* Rule 59: <id_stmt> -> TOKEN_ID TOKEN_ASSIGN <expr> */
static Node* parse_id_stmt(Parser* p)
{
    token_t id_tok;
    if (!parser_expect(p, TOKEN_ID, &id_tok))
        return NULL;
    Pos pos = {id_tok.line, id_tok.col};
    char* name = parser_take_arena_string(p, &id_tok);
    if (name == NULL)
        return NULL;

    if (!parser_expect(p, TOKEN_ASSIGN, NULL))
        return NULL;

    ExprContext rhs_ctx = {false, false, false};
    Node* val = parser_parse_expr(p, rhs_ctx);
    if (val == NULL)
        return NULL;

    Node* assign = parser_make_node(p, N_ASSIGN, pos);
    if (assign == NULL)
        return NULL;
    assign->assign.name = name;
    assign->assign.value = val;
    return assign;
}

/* Rules 68-70: <return_stmt> (never consumes trailing delimiter) */
static Node* parse_return_stmt(Parser* p)
{
    token_t ret_tok;
    if (!parser_expect(p, TOKEN_RETURN, &ret_tok))
        return NULL;
    Pos pos = {ret_tok.line, ret_tok.col};

    Node* ret = parser_make_node(p, N_RETURN_STMT, pos);
    if (ret == NULL)
        return NULL;

    token_type_t next = parser_peek(p, 0).type;
    if (next == TOKEN_NEWLINE || next == TOKEN_SEMICOLON ||
        next == TOKEN_DEDENT || next == TOKEN_ELSE)
    {
        ret->return_stmt.value = NULL;
        return ret;
    }

    ExprContext ret_ctx = {false, false, false};
    Node* val = parser_parse_expr(p, ret_ctx);
    if (val == NULL)
        return NULL;
    ret->return_stmt.value = val;
    return ret;
}

/* Rule 67: <while_stmt> */
static Node* parse_while_stmt(Parser* p)
{
    token_t wh_tok;
    if (!parser_expect(p, TOKEN_WHILE, &wh_tok))
        return NULL;
    Pos pos = {wh_tok.line, wh_tok.col};

    ExprContext cond_ctx = {false, false, false};
    Node* cond = parser_parse_expr(p, cond_ctx);
    if (cond == NULL)
        return NULL;

    if (!parser_expect(p, TOKEN_DO, NULL))
        return NULL;

    Node* body = parse_stmt_branch_body(p);
    if (body == NULL)
        return NULL;

    Node* wh = parser_make_node(p, N_WHILE_STMT, pos);
    if (wh == NULL)
        return NULL;
    wh->while_stmt.cond = cond;
    wh->while_stmt.body = body;
    return wh;
}

/* Rules 79-90: <for_stmt> */

/*
*   AI review:
*   prompt: "Review parse_for_stmt for inline and multiline headers,
*   'by' after 'until', variables named 'to' or 'by' in bounds, and
*   multiple 'if' guards. Does every invalid case trigger error 2?"
 */
static Node* parse_for_stmt(Parser* p)
{
    token_t for_tok;
    if (!parser_expect(p, TOKEN_FOR, &for_tok))
        return NULL;
    Pos pos = {for_tok.line, for_tok.col};

    Node* fnode = parser_make_node(p, N_FOR_STMT, pos);
    if (fnode == NULL)
        return NULL;

    bool multiline_head = false;
    if (parser_peek(p, 0).type == TOKEN_NEWLINE)
    {
        multiline_head = true;
        parser_consume(p);
        if (!parser_expect(p, TOKEN_INDENT, NULL))
            return NULL;
    }

    /* Rule 82: <generator> */
    token_t id_tok;
    if (!parser_expect(p, TOKEN_ID, &id_tok))
        return NULL;
    char* iter_name = parser_take_arena_string(p, &id_tok);
    if (iter_name == NULL)
        return NULL;
    fnode->for_stmt.name = iter_name;

    if (!parser_expect(p, TOKEN_LEFT_ARROW, NULL))
        return NULL;

    ExprContext lower_ctx = {true, false, false};
    Node* from_expr = parser_parse_expr(p, lower_ctx);
    if (from_expr == NULL)
        return NULL;
    fnode->for_stmt.from = from_expr;

    /* Rule 83: <range_op> ("to" | "until") */
    token_t range_tok;
    if (!parser_expect(p, TOKEN_ID, &range_tok))
        return NULL;
    if (range_tok.attr.str != NULL && strcmp(range_tok.attr.str, "to") == 0)
    {
        fnode->for_stmt.range = RANGE_TO;
    }
    else if (range_tok.attr.str != NULL &&
             strcmp(range_tok.attr.str, "until") == 0)
    {
        fnode->for_stmt.range = RANGE_UNTIL;
    }
    else
    {
        parser_free_token_payload(&range_tok);
        parser_set_error(p, 2);
        return NULL;
    }
    parser_free_token_payload(&range_tok);

    ExprContext upper_ctx = {false, true, true};
    Node* to_expr = parser_parse_expr(p, upper_ctx);
    if (to_expr == NULL)
        return NULL;
    fnode->for_stmt.to = to_expr;

    /* Rules 84-85: <opt_step> ("by" allowed only when range == RANGE_TO) */
    if (parser_peek(p, 0).type == TOKEN_ID)
    {
        token_t by_tok = parser_consume(p);
        bool is_by =
            (by_tok.attr.str != NULL && strcmp(by_tok.attr.str, "by") == 0);
        parser_free_token_payload(&by_tok);

        if (!is_by || fnode->for_stmt.range != RANGE_TO)
        {
            parser_set_error(p, 2);
            return NULL;
        }
        ExprContext step_ctx = {false, false, true};
        Node* step_expr = parser_parse_expr(p, step_ctx);
        if (step_expr == NULL)
            return NULL;
        fnode->for_stmt.step = step_expr;
    }
    else
    {
        fnode->for_stmt.step = NULL;
    }

    if (multiline_head)
    {
        if (!parser_expect(p, TOKEN_NEWLINE, NULL))
            return NULL;
        while (parser_peek(p, 0).type == TOKEN_IF)
        {
            parser_consume(p);
            ExprContext guard_ctx = {false, false, true};
            Node* g = parser_parse_expr(p, guard_ctx);
            if (g == NULL)
                return NULL;
            list_append(&fnode->for_stmt.guards, g);
            if (!parser_expect(p, TOKEN_NEWLINE, NULL))
                return NULL;
        }
        if (!parser_expect(p, TOKEN_DEDENT, NULL))
            return NULL;
    }
    else
    {
        while (parser_peek(p, 0).type == TOKEN_IF)
        {
            parser_consume(p);
            ExprContext guard_ctx = {false, false, true};
            Node* g = parser_parse_expr(p, guard_ctx);
            if (g == NULL)
                return NULL;
            list_append(&fnode->for_stmt.guards, g);
        }
    }

    if (!parser_expect(p, TOKEN_DO, NULL))
        return NULL;

    Node* body = parse_stmt_branch_body(p);
    if (body == NULL)
        return NULL;
    fnode->for_stmt.body = body;
    return fnode;
}

/* Wraps a value-yielding expression into a statement node */
static Node* wrap_expr_stmt(Parser* p, Node* expr)
{
    if (expr == NULL)
        return NULL;
    Node* estmt = parser_make_node(p, N_EXPR_STMT, expr->pos);
    if (estmt == NULL)
        return NULL;
    estmt->expr_stmt.expr = expr;
    return estmt;
}

/* Shared dispatch for <stmt> (when allow_var_def == true) and <inline_stmt>
   (false) */
static Node* parse_stmt_common(Parser* p, bool allow_var_def)
{
    token_t tok = parser_peek(p, 0);
    if (p->code != 0)
        return NULL;

    /* Logical-line-start operator check */
    if (p->at_logical_line_start &&
        (tok.type == TOKEN_MINUS || tok.type == TOKEN_NOT ||
         tok.type == TOKEN_PLUS))
    {
        parser_set_error(p, 2);
        return NULL;
    }

    switch (tok.type)
    {
    case TOKEN_VAL:
    case TOKEN_VAR:
        if (!allow_var_def)
        {
            parser_set_error(p, 2);
            return NULL;
        }
        return parse_var_def(p);

    case TOKEN_RETURN:
        return parse_return_stmt(p);

    case TOKEN_WHILE:
        return parse_while_stmt(p);

    case TOKEN_FOR:
        return parse_for_stmt(p);

    case TOKEN_ID:
        if (parser_peek(p, 1).type == TOKEN_ASSIGN)
            return parse_id_stmt(p);
        {
            ExprContext ctx = {false, false, false};
            return wrap_expr_stmt(p, parser_parse_expr(p, ctx));
        }

    case TOKEN_IF:
        /* In statement position an if is a statement, only an if used as an
           operand becomes N_IF_EXPR (see parse_if_construct) */
        return parse_if_construct(p, false);

    default:
        if (parser_can_start_expr(tok.type))
        {
            ExprContext ctx = {false, false, false};
            return wrap_expr_stmt(p, parser_parse_expr(p, ctx));
        }
        parser_set_error(p, 2);
        return NULL;
    }
}

/* <stmt>: a full statement, including val/var definitions */
static Node* parse_stmt(Parser* p)
{
    return parse_stmt_common(p, true);
}

/* <inline_stmt>: the subset of statements allowed as a one-line body */
static Node* parse_inline_stmt(Parser* p)
{
    return parse_stmt_common(p, false);
}

/* Rules 37-53: <stmt_list> and <stmt_end> */

/*
* AI review:
*   prompt: "Check parse_stmt_list for semicolons before DEDENT and
*   statements continuing directly after a block DEDENT."
 */
static bool parse_stmt_list(Parser* p, List* stmts)
{
    for (;;)
    {
        Node* stmt = parse_stmt(p);
        if (stmt == NULL)
            return false;
        list_append(stmts, stmt);

        bool ended_in_dedent = p->last_consumed_dedent;
        token_type_t next = parser_peek(p, 0).type;

        if (next == TOKEN_NEWLINE)
        {
            parser_consume(p); /* Rule 45 */
            if (can_start_stmt(parser_peek(p, 0).type))
                continue; /* Rule 49 */
            break;        /* Rule 50 */
        }
        if (next == TOKEN_SEMICOLON)
        {
            parser_consume(p); /* Rule 46 */
            if (parser_peek(p, 0).type == TOKEN_NEWLINE)
            {
                parser_consume(p); /* Rule 52 */
                if (can_start_stmt(parser_peek(p, 0).type))
                    continue; /* Rule 49 */
                break;        /* Rule 50 */
            }
            if (can_start_stmt(parser_peek(p, 0).type))
                continue; /* Rule 51 */
            break;        /* Rule 53 */
        }
        if (ended_in_dedent && can_start_stmt(next))
        {
            continue; /* Rule 47: block-terminated statement followed directly
                         by next statement */
        }
        break; /* Rule 48 */
    }
    return p->code == 0;
}

/* Rules 13-35: <func_head> and <body> */
static bool parse_func_signature_and_body(Parser* p, const char** out_name,
                                          List* out_param_lists,
                                          Type* out_ret_type,
                                          bool* out_has_ret_type,
                                          Node** out_body)
{
    token_t id_tok;
    if (!parser_expect(p, TOKEN_ID, &id_tok))
        return false;
    *out_name = parser_take_arena_string(p, &id_tok);
    if (*out_name == NULL)
        return false;

    while (parser_peek(p, 0).type == TOKEN_LPAR)
    {
        Node* pgroup = parse_paren_group(p);
        if (pgroup == NULL)
            return false;
        list_append(out_param_lists, pgroup);
    }

    if (parser_peek(p, 0).type == TOKEN_COLON)
    {
        parser_consume(p);
        *out_ret_type = parse_type(p);
        if (p->code != 0)
            return false;
        *out_has_ret_type = true;
    }
    else
    {
        *out_ret_type = TY_UNKNOWN;
        *out_has_ret_type = false;
    }

    if (!parser_expect(p, TOKEN_ASSIGN, NULL))
        return false;

    if (parser_peek(p, 0).type == TOKEN_NEWLINE)
    {
        parser_consume(p);
        *out_body = parse_block(p);
    }
    else
    {
        ExprContext body_ctx = {false, false, false};
        *out_body = parser_parse_expr(p, body_ctx);
        if (*out_body == NULL)
            return false;
        /* Rule 34: an expression that ended in a block (an if-expression)
           already consumed its DEDENT, and no NEWLINE comes after a DEDENT */
        if (!p->last_consumed_dedent &&
            !parser_expect(p, TOKEN_NEWLINE, NULL))
            return false;
    }

    return *out_body != NULL && p->code == 0;
}

/* Rules 8-12: <func_def> */
static Node* parse_func_def(Parser* p)
{
    token_t start_tok = parser_peek(p, 0);
    Pos pos = {start_tok.line, start_tok.col};
    bool is_main = false;

    if (parser_peek(p, 0).type == TOKEN_AT_MAIN)
    {
        parser_consume(p);
        is_main = true;
        if (parser_peek(p, 0).type == TOKEN_NEWLINE)
            parser_consume(p);
    }

    token_t def_tok;
    if (!parser_expect(p, TOKEN_DEF, &def_tok))
        return NULL;
    if (!is_main)
    {
        pos.line = def_tok.line;
        pos.col = def_tok.col;
    }

    Node* fn = parser_make_node(p, N_FUNC_DEF, pos);
    if (fn == NULL)
        return NULL;
    fn->func_def.is_main = is_main;

    if (!parse_func_signature_and_body(
            p, &fn->func_def.name, &fn->func_def.param_lists,
            &fn->func_def.ret_type, &fn->func_def.has_ret_type,
            &fn->func_def.body))
    {
        return NULL;
    }

    return fn;
}

/* Rules 91-96: <ext_def> */
static Node* parse_ext_def(Parser* p)
{
    token_t ext_tok;
    if (!parser_expect(p, TOKEN_EXTENSION, &ext_tok))
        return NULL;
    Pos pos = {ext_tok.line, ext_tok.col};

    if (!parser_expect(p, TOKEN_LPAR, NULL))
        return NULL;
    Node* receiver = parse_param(p);
    if (receiver == NULL)
        return NULL;
    if (!parser_expect(p, TOKEN_RPAR, NULL))
        return NULL;
    if (!parser_expect(p, TOKEN_NEWLINE, NULL))
        return NULL;
    if (!parser_expect(p, TOKEN_INDENT, NULL))
        return NULL;

    Node* ext = parser_make_node(p, N_EXT_BLOCK, pos);
    if (ext == NULL)
        return NULL;
    ext->ext_block.receiver = receiver;

    /* Rule 93: at least one <ext_method> is mandatory */
    do
    {
        token_t def_tok;
        if (!parser_expect(p, TOKEN_DEF, &def_tok))
            return NULL;
        Pos mpos = {def_tok.line, def_tok.col};
        Node* method = parser_make_node(p, N_EXT_METHOD, mpos);
        if (method == NULL)
            return NULL;

        if (!parse_func_signature_and_body(
                p, &method->ext_method.name, &method->ext_method.param_lists,
                &method->ext_method.ret_type, &method->ext_method.has_ret_type,
                &method->ext_method.body))
        {
            return NULL;
        }
        list_append(&ext->ext_block.methods, method);
    } while (parser_peek(p, 0).type == TOKEN_DEF);

    if (!parser_expect(p, TOKEN_DEDENT, NULL))
        return NULL;

    return ext;
}

/*
Rules 1-7: <prog>, <prolog>, <after_prolog>, <top_level>
Returns the AST of a complete program, or NULL with the error code recorded in
*p. Cleanup stays with the caller: it owns the Parser either way.
*/
static Node* parse_program(Parser* p)
{
    /* Rule 2: import ifj26.* */
    token_t imp_tok;
    if (!parser_expect(p, TOKEN_IMPORT, &imp_tok))
        return NULL;
    Pos prog_pos = {imp_tok.line, imp_tok.col};

    token_t pkg_tok;
    if (!parser_expect(p, TOKEN_ID, &pkg_tok))
        return NULL;
    bool valid_pkg =
        (pkg_tok.attr.str != NULL && strcmp(pkg_tok.attr.str, "ifj26") == 0);
    parser_free_token_payload(&pkg_tok);
    if (!valid_pkg)
    {
        parser_set_error(p, 2);
        return NULL;
    }

    if (!parser_expect(p, TOKEN_DOT, NULL))
        return NULL;
    if (!parser_expect(p, TOKEN_MUL, NULL))
        return NULL;

    Node* prog = parser_make_node(p, N_PROGRAM, prog_pos);
    if (prog == NULL)
        return NULL;

    /* Rules 3-4: <after_prolog> */
    if (parser_peek(p, 0).type == TOKEN_EOF)
    {
        parser_consume(p);
        return prog;
    }

    if (!parser_expect(p, TOKEN_NEWLINE, NULL))
        return NULL;

    /* Rules 5-7: <top_level> */
    while (p->code == 0 && parser_peek(p, 0).type != TOKEN_EOF)
    {
        token_type_t t = parser_peek(p, 0).type;
        if (t == TOKEN_AT_MAIN || t == TOKEN_DEF)
        {
            Node* fn = parse_func_def(p);
            if (fn == NULL)
                return NULL;
            list_append(&prog->program.items, fn);
        }
        else if (t == TOKEN_EXTENSION)
        {
            Node* ext = parse_ext_def(p);
            if (ext == NULL)
                return NULL;
            list_append(&prog->program.items, ext);
        }
        else
        {
            parser_set_error(p, 2);
            return NULL;
        }
    }

    if (!parser_expect(p, TOKEN_EOF, NULL))
        return NULL;

    return prog;
}

/* Rules 1-7: <prog>; owns the Parser and releases it on both paths */
int parser_parse(Node** out)
{
    if (out == NULL)
        return 99;
    *out = NULL;

    Parser p = {0};
    p.at_logical_line_start = true;

    Node* prog = parse_program(&p);
    int code = p.code != 0 ? p.code : (prog == NULL ? 2 : 0);
    if (code == 0 && p.undefined_type.line != 0)
    {
        fprintf(stderr, "semantic error 3 at line %d, col %d: undefined type\n",
                p.undefined_type.line, p.undefined_type.col);
        code = 3;
    }

    parser_cleanup(&p);
    if (code != 0)
    {
        ast_release_all();
        return code;
    }

    *out = prog;
    return 0;
}
