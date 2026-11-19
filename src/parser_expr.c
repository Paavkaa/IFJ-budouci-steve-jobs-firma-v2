/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpytlia00 - Adam Pytlik
*/

#include "parser_expr.h"
#include <stdlib.h>
#include <string.h>

/*
Terminals of the expression grammar, in the row/column order of the team's
precedence table (docs/precedencni_tabulka.md). TERM_NOT, TERM_AND and TERM_OR
are the BOOLTHEN operators, they take the same place the
published table gives every other operator of their priority.
*/
typedef enum
{
    TERM_UPLUS,
    TERM_UMINUS,
    TERM_NOT,
    TERM_MUL,
    TERM_DIV,
    TERM_PLUS,
    TERM_MINUS,
    TERM_LT,
    TERM_LEQ,
    TERM_GT,
    TERM_GEQ,
    TERM_EQ,
    TERM_NEQ,
    TERM_AND,
    TERM_OR,
    TERM_LPAR,
    TERM_RPAR,
    TERM_OPERAND,
    TERM_END,
    TERM_COUNT
} TermType;

/*
Row = terminal nearest the stack top, column = current input symbol:
'<' shift and open a handle marker, '>' reduce the handle, '=' shift the
closing parenthesis, '-' is an empty cell of the table and returns error 2.
The relational and equality levels are not associative, hence the '-' cells
on their diagonals.
*/
static const char precedence[TERM_COUNT][TERM_COUNT + 1] = {
    "<<<>>>>>>>>>>>><><>", /* +u */
    "<<<>>>>>>>>>>>><><>", /* -u */
    "<<<>>>>>>>>>>>><><>", /* !  */
    "<<<>>>>>>>>>>>><><>", /* *  */
    "<<<>>>>>>>>>>>><><>", /* /  */
    "<<<<<>>>>>>>>>><><>", /* +  */
    "<<<<<>>>>>>>>>><><>", /* -  */
    "<<<<<<<---->>>><><>", /* <  */
    "<<<<<<<---->>>><><>", /* <= */
    "<<<<<<<---->>>><><>", /* >  */
    "<<<<<<<---->>>><><>", /* >= */
    "<<<<<<<<<<<-->><><>", /* == */
    "<<<<<<<<<<<-->><><>", /* != */
    "<<<<<<<<<<<<<>><><>", /* && */
    "<<<<<<<<<<<<<<><><>", /* || */
    "<<<<<<<<<<<<<<<<=<-", /* (  */
    "--->>>>>>>>>>>>->->", /* )  */
    "--->>>>>>>>>>>>->->", /* i  */
    "<<<<<<<<<<<<<<<<-<-", /* $  */
};

/* Symbol stack entries that are not expression terminals */
#define STACK_MARKER (-1) /* handle marker inserted by a '<' shift */
#define STACK_EXPR (-2)   /* reduced <expr> */

typedef struct
{
    int sym;         /* TERM_* (>= 0), STACK_MARKER or STACK_EXPR */
    Node* node;      /* operand or reduced expression */
    token_type_t op; /* token behind a shifted operator, labels a reduction */
    Pos pos;         /* source position of a shifted symbol */
} StackSymbol;

typedef struct
{
    StackSymbol* items;
    size_t count;
    size_t cap;
} SymbolStack;

/* Appends one symbol, growing the buffer by doubling, 99 when malloc fails */
static bool expr_push(Parser* p, SymbolStack* s, StackSymbol sym)
{
    if (s->count == s->cap)
    {
        size_t cap = s->cap == 0 ? 32 : s->cap * 2;
        StackSymbol* items = realloc(s->items, cap * sizeof *items);
        if (items == NULL)
        {
            parser_set_error(p, 99);
            return false;
        }
        s->items = items;
        s->cap = cap;
    }
    s->items[s->count++] = sym;
    return true;
}

/* Index of the terminal nearest the stack top, 0 is the bottom $ */
static size_t expr_top_terminal(const SymbolStack* s)
{
    size_t i = s->count;
    while (i > 0)
    {
        i--;
        if (s->items[i].sym >= 0)
            return i;
    }
    return 0;
}

/* Index of the handle marker nearest the stack top, s->count when absent */
static size_t expr_top_marker(const SymbolStack* s)
{
    size_t i = s->count;
    while (i > 0)
    {
        i--;
        if (s->items[i].sym == STACK_MARKER)
            return i;
    }
    return s->count;
}

/*
Inserts a handle marker right after the terminal nearest the stack top, so a
nonterminal already above that terminal stays above the new marker and is part
of the next handle.
*/
static bool expr_insert_marker(Parser* p, SymbolStack* s)
{
    size_t at = expr_top_terminal(s) + 1;
    StackSymbol marker = {STACK_MARKER, NULL, 0, {0, 0}};

    if (!expr_push(p, s, marker))
        return false;
    for (size_t i = s->count - 1; i > at; i--)
        s->items[i] = s->items[i - 1];
    s->items[at] = marker;
    return true;
}

/*
Returns the single reduced expression of a finished stack: the only symbols
left are the bottom $, handle markers of shifts that never opened a handle,
and exactly one <expr>. NULL when the stack does not have that shape.
*/
static Node* expr_accepted(const SymbolStack* s)
{
    Node* expr = NULL;
    for (size_t i = 1; i < s->count; i++)
    {
        if (s->items[i].sym == STACK_MARKER)
            continue;
        if (s->items[i].sym != STACK_EXPR || expr != NULL)
            return NULL;
        expr = s->items[i].node;
    }
    return expr;
}

/* '$'-terminated inputs of a binary operator in the table */
static bool term_is_binary(int sym)
{
    return sym >= TERM_MUL && sym <= TERM_OR;
}

/*
Reduces the handle above the topmost marker by one <expr>, NULL and an error
code when no grammar rule matches the handle.
*/
static Node* expr_reduce(Parser* p, SymbolStack* s)
{
    size_t marker = expr_top_marker(s);
    if (marker >= s->count)
    {
        parser_set_error(p, 2);
        return NULL;
    }

    StackSymbol* h = &s->items[marker + 1];
    size_t n = s->count - marker - 1;
    Node* node = NULL;

    if (n == 1 && h[0].sym == TERM_OPERAND)
    {
        node = h[0].node; /* rule 1: E -> i */
    }
    else if (n == 3 && h[0].sym == TERM_LPAR && h[1].sym == STACK_EXPR &&
             h[2].sym == TERM_RPAR)
    {
        node = h[1].node; /* rule 2: E -> ( E ) */
    }
    else if (n == 2 && h[0].sym == TERM_LPAR && h[1].sym == TERM_RPAR)
    {
        /* Spec 1.3, p.3: the Unit literal is written '()'; the cell [(, )] is
           '=', so the handle ( ) needs its own rule. The AST has no Unit
           literal kind, so it is an N_IDENT named "()". */
        node = parser_make_node(p, N_IDENT, h[0].pos);
        if (node == NULL)
            return NULL;
        node->ident.name = ast_strdup(UNIT_LITERAL_NAME);
        if (node->ident.name == NULL)
        {
            parser_set_error(p, 99);
            return NULL;
        }
    }
    else if (n == 2 && (h[0].sym == TERM_UMINUS || h[0].sym == TERM_NOT) &&
             h[1].sym == STACK_EXPR)
    {
        /* rule 13/<BOOLTHEN>: E -> -u E, E -> ! E */
        node = parser_make_node(p, N_UNARY_OP, h[0].pos);
        if (node == NULL)
            return NULL;
        node->unary_op.op = h[0].op;
        node->unary_op.operand = h[1].node;
    }
    else if (n == 3 && h[0].sym == STACK_EXPR && term_is_binary(h[1].sym) &&
             h[2].sym == STACK_EXPR)
    {
        /* rules 3-12/<BOOLTHEN>: E -> E op E */
        node = parser_make_node(p, N_BIN_OP, h[1].pos);
        if (node == NULL)
            return NULL;
        node->bin_op.op = h[1].op;
        node->bin_op.lhs = h[0].node;
        node->bin_op.rhs = h[2].node;
    }
    else
    {
        /* Includes '+u E': unary plus is optional and has no rule (Spec 4,
           p.8), so it ends here like any other missing handle. */
        parser_set_error(p, 2);
        return NULL;
    }

    s->count = marker;
    StackSymbol expr = {STACK_EXPR, node, 0, {0, 0}};
    if (!expr_push(p, s, expr))
        return NULL;
    return node;
}

/*
Parses a single parenthesized argument list: '(' [ expr (',' expr)* [','] ] ')'
Enforces multiline-only trailing commas (comma.line < rpar.line).
*/
static Node* parse_arg_list_group(Parser* p)
{
    token_t lpar;
    if (!parser_expect(p, TOKEN_LPAR, &lpar))
        return NULL;

    Pos pos = {lpar.line, lpar.col};
    Node* group = parser_make_node(p, N_ARG_LIST, pos);
    if (group == NULL)
        return NULL;

    ExprContext arg_ctx = {false, false, false};
    if (parser_peek(p, 0).type != TOKEN_RPAR)
    {
        Node* first = parser_parse_expr(p, arg_ctx);
        if (first == NULL)
            return NULL;
        list_append(&group->arg_list.args, first);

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
            Node* next_arg = parser_parse_expr(p, arg_ctx);
            if (next_arg == NULL)
                return NULL;
            list_append(&group->arg_list.args, next_arg);
        }
    }

    if (!parser_expect(p, TOKEN_RPAR, NULL))
        return NULL;
    return group;
}

/*
Parses one atom: a literal, an identifier (with its argument groups) or a
structural if-expression. Parentheses are not atoms here - the precedence
analysis shifts them as terminals of the table.
*/
static Node* parse_atom(Parser* p)
{
    token_t tok = parser_peek(p, 0);
    if (p->code != 0)
        return NULL;

    Pos pos = {tok.line, tok.col};

    switch (tok.type)
    {
    case TOKEN_INT_LIT:
    {
        tok = parser_consume(p);
        Node* n = parser_make_node(p, N_INT_LIT, pos);
        if (n != NULL)
            n->int_lit.value = tok.attr.int_val;
        return n;
    }
    case TOKEN_DOUBLE_LIT:
    {
        tok = parser_consume(p);
        Node* n = parser_make_node(p, N_DOUBLE_LIT, pos);
        if (n != NULL)
            n->double_lit.value = tok.attr.dbl_val;
        return n;
    }
    case TOKEN_STRING_LIT:
    {
        tok = parser_consume(p);
        char* s = parser_take_arena_string(p, &tok);
        if (s == NULL)
            return NULL;
        Node* n = parser_make_node(p, N_STRING_LIT, pos);
        if (n != NULL)
            n->string_lit.value = s;
        return n;
    }
    case TOKEN_TRUE_LIT:
    case TOKEN_FALSE_LIT:
    {
        bool value = tok.type == TOKEN_TRUE_LIT;
        parser_consume(p);
        Node* n = parser_make_node(p, N_BOOL_LIT, pos);
        if (n != NULL)
            n->bool_lit.value = value;
        return n;
    }
    case TOKEN_ID:
    {
        tok = parser_consume(p);
        char* name = parser_take_arena_string(p, &tok);
        if (name == NULL)
            return NULL;

        if (parser_peek(p, 0).type != TOKEN_LPAR)
        {
            Node* id = parser_make_node(p, N_IDENT, pos);
            if (id != NULL)
                id->ident.name = name;
            return id;
        }

        /* FUNEXP: every argument group right after the name is a call */
        Node* call = parser_make_node(p, N_CALL, pos);
        if (call == NULL)
            return NULL;
        call->call.name = name;
        while (parser_peek(p, 0).type == TOKEN_LPAR)
        {
            Node* args = parse_arg_list_group(p);
            if (args == NULL)
                return NULL;
            list_append(&call->call.arg_lists, args);
        }
        return call;
    }
    case TOKEN_IF:
        return parser_parse_if_expr(p);

    default:
        parser_set_error(p, 2);
        return NULL;
    }
}

/*
Parses one operand: an atom followed by any postfix chain of '.member' and
'(...)' argument groups ('x.length', 'x.plus(12)', 'x.foo()(1)').
*/
static Node* parse_operand(Parser* p)
{
    Node* expr = parse_atom(p);
    if (expr == NULL)
        return NULL;

    while (p->code == 0 && parser_peek(p, 0).type == TOKEN_DOT)
    {
        token_t dot = parser_consume(p);
        token_t id_tok;
        if (!parser_expect(p, TOKEN_ID, &id_tok))
            return NULL;
        char* member_name = parser_take_arena_string(p, &id_tok);
        if (member_name == NULL)
            return NULL;

        Pos pos = {dot.line, dot.col};
        Node* mem = parser_make_node(p, N_MEMBER, pos);
        if (mem == NULL)
            return NULL;
        mem->member.receiver = expr;
        mem->member.name = member_name;

        while (parser_peek(p, 0).type == TOKEN_LPAR)
        {
            Node* args = parse_arg_list_group(p);
            if (args == NULL)
                return NULL;
            list_append(&mem->member.arg_lists, args);
        }
        expr = mem;
    }

    return expr;
}

/* Maps the current input token to its table terminal, false is error 2 */
static bool classify_token(Parser* p, ExprContext ctx, TermType prev,
                           size_t open_parens, TermType* out)
{
    token_t tok = parser_peek(p, 0);
    bool after_operand = prev == TERM_OPERAND || prev == TERM_RPAR;

    switch (tok.type)
    {
    case TOKEN_EOF:
    case TOKEN_NEWLINE:
    case TOKEN_SEMICOLON:
    case TOKEN_DEDENT:
    case TOKEN_THEN:
    case TOKEN_DO:
    case TOKEN_ELSE:
    case TOKEN_COMMA:
    case TOKEN_ASSIGN:
        *out = TERM_END;
        return true;

    case TOKEN_RPAR:
        /* A ')' closes a parenthesis opened by this expression only; any
           other one terminates the expression for its caller (Spec 1.2, p.3) */
        *out = open_parens == 0 ? TERM_END : TERM_RPAR;
        return true;

    case TOKEN_LPAR:
        *out = TERM_LPAR;
        return true;

    case TOKEN_ID:
        /* "to"/"until"/"by" are ordinary identifiers unless the expression
           is already complete */
        if (after_operand && tok.attr.str != NULL && ctx.stop_at_range_op &&
            (strcmp(tok.attr.str, "to") == 0 ||
             strcmp(tok.attr.str, "until") == 0))
        {
            *out = TERM_END;
            return true;
        }
        if (after_operand && tok.attr.str != NULL && ctx.stop_at_by &&
            strcmp(tok.attr.str, "by") == 0)
        {
            *out = TERM_END;
            return true;
        }
        *out = TERM_OPERAND;
        return true;

    case TOKEN_INT_LIT:
    case TOKEN_DOUBLE_LIT:
    case TOKEN_STRING_LIT:
    case TOKEN_TRUE_LIT:
    case TOKEN_FALSE_LIT:
        *out = TERM_OPERAND;
        return true;

    case TOKEN_IF:
        /* After a complete operand an 'if' opens the next guard of a for-head,
           elsewhere it is an if-expression operand */
        *out = (after_operand && ctx.stop_at_if) ? TERM_END : TERM_OPERAND;
        return true;

    /* The lexer does not separate unary from binary +/- (lexer.h), the
       previous terminal of this expression decides */
    case TOKEN_PLUS:
        *out = after_operand ? TERM_PLUS : TERM_UPLUS;
        return true;
    case TOKEN_MINUS:
        *out = after_operand ? TERM_MINUS : TERM_UMINUS;
        return true;
    case TOKEN_NOT:
        *out = TERM_NOT;
        return true;
    case TOKEN_MUL:
        *out = TERM_MUL;
        return true;
    case TOKEN_DIV:
        *out = TERM_DIV;
        return true;
    case TOKEN_LT:
        *out = TERM_LT;
        return true;
    case TOKEN_LEQ:
        *out = TERM_LEQ;
        return true;
    case TOKEN_GT:
        *out = TERM_GT;
        return true;
    case TOKEN_GEQ:
        *out = TERM_GEQ;
        return true;
    case TOKEN_EQ:
        *out = TERM_EQ;
        return true;
    case TOKEN_NEQ:
        *out = TERM_NEQ;
        return true;
    case TOKEN_AND:
        *out = TERM_AND;
        return true;
    case TOKEN_OR:
        *out = TERM_OR;
        return true;

    default:
        parser_set_error(p, 2);
        return false;
    }
}

/* Shifts one terminal onto the stack; operands are parsed and consumed here */
static bool expr_shift(Parser* p, SymbolStack* s, TermType in,
                       size_t* open_parens)
{
    StackSymbol sym = {(int)in, NULL, 0, {0, 0}};

    if (in == TERM_OPERAND)
    {
        sym.node = parse_operand(p);
        if (sym.node == NULL)
            return false;
        sym.pos = sym.node->pos;
    }
    else
    {
        token_t tok = parser_consume(p);
        sym.op = tok.type;
        sym.pos.line = tok.line;
        sym.pos.col = tok.col;
        if (in == TERM_LPAR)
        {
            (*open_parens)++;
        }
        else if (in == TERM_RPAR && *open_parens > 0)
        {
            (*open_parens)--;
        }
    }

    return expr_push(p, s, sym);
}

/*
Precedence syntactic analysis: the stack starts with $, the table decides
shift/reduce against the current input symbol, and a '>' looks for the
grammar rule matching the handle above the topmost marker. Accepting requires
the bottom $ and exactly one <expr> on the stack.
*/
static Node* expr_parse(Parser* p, ExprContext ctx)
{
    SymbolStack s = {0};
    TermType prev = TERM_END; /* terminal behind the last shifted symbol */
    size_t open_parens = 0;
    Node* result = NULL;
    StackSymbol bottom = {TERM_END, NULL, 0, {0, 0}};

    if (!expr_push(p, &s, bottom))
        return NULL;

    for (;;)
    {
        if (p->code != 0)
            goto done;

        TermType in;
        if (!classify_token(p, ctx, prev, open_parens, &in))
            goto done;

        TermType top = (TermType)s.items[expr_top_terminal(&s)].sym;
        if (top == TERM_END && in == TERM_END)
        {
            /* R3: acceptance is the loop condition, not a table cell */
            result = expr_accepted(&s);
            if (result == NULL)
                parser_set_error(p, 2);
            goto done;
        }

        char action = precedence[top][in];
        if (action == '<')
        {
            if (!expr_insert_marker(p, &s) ||
                !expr_shift(p, &s, in, &open_parens))
                goto done;
            prev = in;
        }
        else if (action == '=')
        {
            if (!expr_shift(p, &s, in, &open_parens))
                goto done;
            prev = in;
        }
        else if (action == '>')
        {
            if (expr_reduce(p, &s) == NULL)
                goto done;
        }
        else if (open_parens == 0 && in == TERM_OPERAND &&
                 (top == TERM_OPERAND || top == TERM_RPAR))
        {
            /*
            Two operands in a row: the expression is over and the next token
            belongs to the enclosing construct. The lexer reports no NEWLINE
            between a DEDENT and the token after it, so this is how an
            expression whose operand ended in a block stops.
            A same-line violation still fails in the caller, which
            demands a separator next.
            */
            if (expr_reduce(p, &s) == NULL)
                goto done;
            result = expr_accepted(&s);
            if (result == NULL)
                parser_set_error(p, 2);
            goto done;
        }
        else
        {
            /* Empty table cell (R1): a construct the grammar does not allow */
            parser_set_error(p, 2);
            goto done;
        }
    }

done:
    free(s.items);
    return result;
}

/*
Returns true when the token can begin an expression; the structural parser
uses it to decide whether a line or block continues.
*/
bool parser_can_start_expr(token_type_t t)
{
    switch (t)
    {
    case TOKEN_ID:
    case TOKEN_INT_LIT:
    case TOKEN_DOUBLE_LIT:
    case TOKEN_STRING_LIT:
    case TOKEN_TRUE_LIT:
    case TOKEN_FALSE_LIT:
    case TOKEN_LPAR:
    case TOKEN_MINUS:
    case TOKEN_NOT:
    case TOKEN_IF:
        return true;
    default:
        return false;
    }
}

/* Parses one complete expression and leaves the terminating token unconsumed */
Node* parser_parse_expr(Parser* p, ExprContext ctx)
{
    return expr_parse(p, ctx);
}

/* Result of the last parse_expr() call, for the one-shot entry below */
static int one_shot_status;

/*
Parses exactly one expression from the current lexer position for callers
that have no Parser of their own (the unit tests of the expression core).
The expression must be followed by a line end or the end of input, so an
input holding more than one expression is still a syntax error.
*/
Node* parse_expr(void)
{
    Parser p = {0};
    p.at_logical_line_start = true;
    ExprContext ctx = {false, false, false};

    Node* root = parser_parse_expr(&p, ctx);
    if (root != NULL && p.code == 0)
    {
        token_type_t next = parser_peek(&p, 0).type;
        if (next != TOKEN_NEWLINE && next != TOKEN_EOF &&
            next != TOKEN_SEMICOLON && next != TOKEN_DEDENT)
        {
            parser_set_error(&p, 2);
        }
    }

    parser_release(&p);
    one_shot_status = p.code;
    return p.code == 0 ? root : NULL;
}

/* Error code of the last parse_expr(): 0, 2 (syntax) or 99 (internal) */
int parse_expr_status(void)
{
    return one_shot_status;
}
