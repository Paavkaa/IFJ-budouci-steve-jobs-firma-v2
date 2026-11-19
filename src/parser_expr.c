/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpytlia00 - Adam Pytlik
*/

#include "parser_expr.h"
#include <string.h>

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

static bool is_expr_stop_token(Parser* p, ExprContext ctx)
{
    token_t tok = parser_peek(p, 0);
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
    case TOKEN_RPAR:
    case TOKEN_ASSIGN:
        return true;
    case TOKEN_ID:
        if (ctx.stop_at_range_op && tok.attr.str != NULL &&
            (strcmp(tok.attr.str, "to") == 0 ||
             strcmp(tok.attr.str, "until") == 0))
        {
            return true;
        }
        if (ctx.stop_at_by && tok.attr.str != NULL &&
            strcmp(tok.attr.str, "by") == 0)
        {
            return true;
        }
        return false;
    default:
        return false;
    }
}

static int binary_precedence(token_type_t op)
{
    switch (op)
    {
    case TOKEN_OR:
        return 1;
    case TOKEN_AND:
        return 2;
    case TOKEN_EQ:
    case TOKEN_NEQ:
        return 3;
    case TOKEN_LT:
    case TOKEN_LEQ:
    case TOKEN_GT:
    case TOKEN_GEQ:
        return 4;
    case TOKEN_PLUS:
    case TOKEN_MINUS:
        return 5;
    case TOKEN_MUL:
    case TOKEN_DIV:
        return 6;
    default:
        return 0;
    }
}

/*
Parses a single parenthesized argument list: `(` [ expr (`,` expr)* [`,`] ] `)`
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

    ExprContext arg_ctx = {false, false};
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

static Node* parse_primary(Parser* p)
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
    {
        parser_consume(p);
        Node* n = parser_make_node(p, N_BOOL_LIT, pos);
        if (n != NULL)
            n->bool_lit.value = true;
        return n;
    }
    case TOKEN_FALSE_LIT:
    {
        parser_consume(p);
        Node* n = parser_make_node(p, N_BOOL_LIT, pos);
        if (n != NULL)
            n->bool_lit.value = false;
        return n;
    }
    case TOKEN_ID:
    {
        tok = parser_consume(p);
        char* name = parser_take_arena_string(p, &tok);
        if (name == NULL)
            return NULL;

        if (parser_peek(p, 0).type == TOKEN_LPAR)
        {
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

        Node* id = parser_make_node(p, N_IDENT, pos);
        if (id != NULL)
            id->ident.name = name;
        return id;
    }
    case TOKEN_LPAR:
    {
        parser_consume(p);
        ExprContext inner_ctx = {false, false};
        Node* inner = parser_parse_expr(p, inner_ctx);
        if (inner == NULL)
            return NULL;
        if (!parser_expect(p, TOKEN_RPAR, NULL))
            return NULL;
        return inner;
    }
    case TOKEN_IF:
        return parser_parse_if_expr(p);

    default:
        parser_set_error(p, 2);
        return NULL;
    }
}

/*
Parses a primary atom followed by any postfix chain of `.member` and `(...)`
argument groups (`x.length`, `x.plus(12)`, `number.floor.toInt`, `x.foo()(1)`).
*/
static Node* parse_postfix(Parser* p)
{
    Node* expr = parse_primary(p);
    if (expr == NULL)
        return NULL;

    while (p->code == 0)
    {
        if (parser_peek(p, 0).type == TOKEN_DOT)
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
        else if (parser_peek(p, 0).type == TOKEN_LPAR)
        {
            parser_set_error(p, 2);
            return NULL;
        }
        else
        {
            break;
        }
    }

    return expr;
}

static Node* parse_unary(Parser* p)
{
    token_t tok = parser_peek(p, 0);
    if (p->code != 0)
        return NULL;

    if (tok.type == TOKEN_MINUS || tok.type == TOKEN_NOT)
    {
        tok = parser_consume(p);
        Node* operand = parse_unary(p);
        if (operand == NULL)
            return NULL;
        Pos pos = {tok.line, tok.col};
        Node* un = parser_make_node(p, N_UNARY_OP, pos);
        if (un == NULL)
            return NULL;
        un->unary_op.op = tok.type;
        un->unary_op.operand = operand;
        return un;
    }

    return parse_postfix(p);
}

static Node* parse_expr_prec(Parser* p, int min_prec, ExprContext ctx)
{
    Node* lhs = parse_unary(p);
    if (lhs == NULL)
        return NULL;

    while (p->code == 0)
    {
        if (is_expr_stop_token(p, ctx))
            break;

        token_t op_tok = parser_peek(p, 0);
        int prec = binary_precedence(op_tok.type);
        if (prec == 0 || prec < min_prec)
            break;

        op_tok = parser_consume(p);
        Node* rhs = parse_expr_prec(p, prec + 1, ctx);
        if (rhs == NULL)
            return NULL;

        Pos pos = {op_tok.line, op_tok.col};
        Node* bin = parser_make_node(p, N_BIN_OP, pos);
        if (bin == NULL)
            return NULL;
        bin->bin_op.op = op_tok.type;
        bin->bin_op.lhs = lhs;
        bin->bin_op.rhs = rhs;
        lhs = bin;
    }

    return lhs;
}

Node* parser_parse_expr(Parser* p, ExprContext ctx)
{
    return parse_expr_prec(p, 1, ctx);
}