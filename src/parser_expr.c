#include "parser_expr.h"

#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>

#include "lexer.h"
#include "parser_expr_internal.h"

/* TODO: po dopsani parser.c se oboji presune do sdileneho stavu parseru
   (viz kontrakt v parser_expr.h) */
static token_t current;
static int error_code;
static bool expect_operand;

static void consume(sym_t shifted)
{
    expect_operand = !(shifted == SYM_ID || shifted == SYM_RPAR);
    current = lexer_next_token();
}

/*                    +u  -u  *   /   +   -   <   <=  >   >=  ==  !=  (   )   i   $    */
static const char prec_table[SYM_COUNT][SYM_COUNT] = {
    /* +u  */ {'<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* -u  */ {'<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* *   */ {'<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* /   */ {'<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* +   */ {'<', '<', '<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* -   */ {'<', '<', '<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* <   */ {'<', '<', '<', '<', '<', '<', '-', '-', '-', '-', '>', '>', '<', '>', '<', '>'},
    /* <=  */ {'<', '<', '<', '<', '<', '<', '-', '-', '-', '-', '>', '>', '<', '>', '<', '>'},
    /* >   */ {'<', '<', '<', '<', '<', '<', '-', '-', '-', '-', '>', '>', '<', '>', '<', '>'},
    /* >=  */ {'<', '<', '<', '<', '<', '<', '-', '-', '-', '-', '>', '>', '<', '>', '<', '>'},
    /* ==  */ {'<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '-', '-', '<', '>', '<', '>'},
    /* !=  */ {'<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '-', '-', '<', '>', '<', '>'},
    /* (   */ {'<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '=', '<', '-'},
    /* )   */ {'-', '-', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '-', '>', '-', '>'},
    /* i   */ {'-', '-', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '-', '>', '-', '>'},
    /* $   */ {'<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '-', '<', '-'},
};

static const rule_t rules[] = {
    {1, 1, {{IT_TERM, SYM_ID}}}, /* E -> i */
    {2, 3, {{IT_TERM, SYM_LPAR}, {IT_NONTERM, 0}, {IT_TERM, SYM_RPAR}}}, /* E -> ( E ) */
    {3, 3, {{IT_NONTERM, 0}, {IT_TERM, SYM_MUL}, {IT_NONTERM, 0}}}, /* E -> E * E */
    {4, 3, {{IT_NONTERM, 0}, {IT_TERM, SYM_DIV}, {IT_NONTERM, 0}}}, /* E -> E / E */
    {5, 3, {{IT_NONTERM, 0}, {IT_TERM, SYM_PLUS}, {IT_NONTERM, 0}}}, /* E -> E + E */
    {6, 3, {{IT_NONTERM, 0}, {IT_TERM, SYM_MINUS}, {IT_NONTERM, 0}}}, /* E -> E - E */
    {7, 3, {{IT_NONTERM, 0}, {IT_TERM, SYM_LT}, {IT_NONTERM, 0}}}, /* E -> E < E */
    {8, 3, {{IT_NONTERM, 0}, {IT_TERM, SYM_LEQ}, {IT_NONTERM, 0}}}, /* E -> E <= E */
    {9, 3, {{IT_NONTERM, 0}, {IT_TERM, SYM_GT}, {IT_NONTERM, 0}}}, /* E -> E > E */
    {10, 3, {{IT_NONTERM, 0}, {IT_TERM, SYM_GEQ}, {IT_NONTERM, 0}}}, /* E -> E >= E */
    {11, 3, {{IT_NONTERM, 0}, {IT_TERM, SYM_EQ}, {IT_NONTERM, 0}}}, /* E -> E == E */
    {12, 3, {{IT_NONTERM, 0}, {IT_TERM, SYM_NEQ}, {IT_NONTERM, 0}}}, /* E -> E != E */
    {13, 2, {{IT_TERM, SYM_UMINUS}, {IT_NONTERM, 0}}}, /* E -> -u E */
};

static bool push(stack_t* stack, item_t item)
{
    if (stack->len == stack->cap)
    {
        size_t new_cap = stack->cap == 0 ? 4 : stack->cap * 2;
        item_t* new_items = realloc(stack->items, new_cap * sizeof(item_t));
        if (new_items == NULL)
        {
            return false;
        }
        stack->items = new_items;
        stack->cap = new_cap;
    }
    stack->items[stack->len++] = item;

    return true;
}

static item_t pop(stack_t* stack)
{
    assert(stack->len > 0);

    item_t item = stack->items[stack->len - 1];
    stack->len--;

    return item;
}

static item_t top(const stack_t* stack)
{
    assert(stack->len > 0);

    return stack->items[stack->len - 1];
}

static item_t highest_terminal(const stack_t* stack)
{
    for (size_t i = stack->len; i > 0; i--)
    {
        if (stack->items[i - 1].kind == IT_TERM)
        {
            return stack->items[i - 1];
        }
    }

    assert(false);
    return (item_t){0};
}

static bool shift_with_mark(stack_t* stack, sym_t sym, token_t token)
{
    const item_t mark = {.kind = IT_MARK};
    const item_t term = {.kind = IT_TERM, .sym = sym, .token = token};

    if (top(stack).kind == IT_TERM)
    {
        return push(stack, mark) && push(stack, term);
    }

    const item_t above = pop(stack);
    return push(stack, mark) && push(stack, above) && push(stack, term);
}

static sym_t map(token_type_t token, bool expect_operand)
{
    switch (token)
    {
    case TOKEN_PLUS: return SYM_PLUS;
    case TOKEN_MINUS:
        if (expect_operand)
        {
            return SYM_UMINUS;
        }
        return SYM_MINUS;
    case TOKEN_MUL: return SYM_MUL;
    case TOKEN_DIV: return SYM_DIV;
    case TOKEN_LT: return SYM_LT;
    case TOKEN_LEQ: return SYM_LEQ;
    case TOKEN_GT: return SYM_GT;
    case TOKEN_GEQ: return SYM_GEQ;
    case TOKEN_EQ: return SYM_EQ;
    case TOKEN_NEQ: return SYM_NEQ;
    case TOKEN_LPAR: return SYM_LPAR;
    case TOKEN_RPAR: return SYM_RPAR;
    case TOKEN_ID:
    case TOKEN_INT_LIT:
    case TOKEN_DOUBLE_LIT:
    case TOKEN_STRING_LIT: return SYM_ID;
    default: return SYM_DOLLAR;
    }
}

/* TODO: docasne, nez parser.c prevezme sdileny parser_status() (viz #36) */
int parse_expr_status(void)
{
    return error_code;
}

static size_t find_mark(const stack_t* stack)
{
    for (size_t i = stack->len; i > 0; i--)
    {
        if (stack->items[i - 1].kind == IT_MARK)
        {
            return i - 1;
        }
    }

    assert(false);
    return 0;
}

static const rule_t* match_rule(const item_t* handle, size_t len)
{
    if (len > 3)
    {
        return NULL;
    }

    for (size_t r = 0; r < sizeof(rules) / sizeof(rules[0]); r++)
    {
        const rule_t* rule = &rules[r];
        if (rule->len != len)
        {
            continue;
        }

        bool same = true;
        for (size_t i = 0; i < len; i++)
        {
            const rsym_t* want = &rule->rhs[i];
            if (handle[i].kind != want->kind
                || (want->kind == IT_TERM && handle[i].sym != want->sym))
            {
                same = false;
                break;
            }
        }

        if (same)
        {
            return rule;
        }
    }
    return NULL;
}

static void free_token(const token_t* token)
{
    if (token->type == TOKEN_ID || token->type == TOKEN_STRING_LIT)
    {
        free(token->attr.str);
    }
}

static bool reduce(stack_t* stack)
{
    const size_t mark = find_mark(stack);
    const size_t len = stack->len - mark - 1;

    const rule_t* rule = match_rule(&stack->items[mark + 1], len);
    if (rule == NULL)
    {
        error_code = 2;
        return false;
    }

    (void)rule->number; /* TODO krok 6: #38 podle nej postavi uzel AST */

    for (size_t i = mark + 1; i < stack->len; i++)
    {
        /* #38 si z tokenu vezme typ a pozici driv, nez to tady uvolnime */
        if (stack->items[i].kind == IT_TERM)
        {
            free_token(&stack->items[i].token);
        }
    }

    stack->len = mark;
    if (!push(stack, (item_t){.kind = IT_NONTERM}))
    {
        error_code = 99;
        return false;
    }

    return true;
}

static Node* parse_expr_cleanup(stack_t* stack, Node* result)
{
    for (size_t i = 0; i < stack->len; i++)
    {
        if (stack->items[i].kind == IT_TERM)
        {
            free_token(&stack->items[i].token);
        }
    }

    if (error_code != 0)
    {
        free_token(&current);
    }

    free(stack->items);
    return result;
}

Node* parse_expr(void)
{
    stack_t stack = {0};
    Node* result = NULL;

    error_code = 0;
    expect_operand = true;

    /* TODO: prvni token ma byt podle kontraktu drzet uz volajici */
    current = lexer_next_token();

    const item_t bottom = {
        .kind = IT_TERM,
        .sym = SYM_DOLLAR,
        .token = {.type = TOKEN_COUNT}
    };

    if (!push(&stack, bottom))
    {
        error_code = 99;
        return parse_expr_cleanup(&stack, NULL);
    }

    do
    {
        const sym_t highest = highest_terminal(&stack).sym;
        const sym_t shifted = map(current.type, expect_operand);

        switch (prec_table[highest][shifted])
        {
        case '=':
            if (!push(&stack, (item_t){.kind = IT_TERM, .sym = shifted, .token = current}))
            {
                error_code = 99;
                return parse_expr_cleanup(&stack, result);
            }
            consume(shifted);
            break;

        case '<':
            if (!shift_with_mark(&stack, shifted, current))
            {
                error_code = 99;
                return parse_expr_cleanup(&stack, result);
            }
            consume(shifted);
            break;

        case '>':
            if (!reduce(&stack))
            {
                return parse_expr_cleanup(&stack, result);
            }
            break;

        case '-':
            error_code = 2;
            return parse_expr_cleanup(&stack, result);

        default:
            assert(false);
            error_code = 99;
            return parse_expr_cleanup(&stack, result);
        }
    }
    while (!(map(current.type, expect_operand) == SYM_DOLLAR
        && highest_terminal(&stack).sym == SYM_DOLLAR));

    return parse_expr_cleanup(&stack, result);
}
