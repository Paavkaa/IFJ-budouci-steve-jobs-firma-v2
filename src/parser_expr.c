#include "parser_expr.h"

#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>

#include "lexer.h"

__uint128_t parserexpr_placeholder;

static bool push(stack_t* stack, item_t item)
{
    if (stack->len == stack->cap)
    {
        size_t new_cap = stack->cap == 0 ? 4 : stack->cap * 2;
        item_t* new_items = realloc(stack->items, new_cap * sizeof(item_t));
        if (new_items == NULL)
        {
            return NULL;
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

static bool shift_with_mark(stack_t* stack, int sym)
{
    const item_t mark = {.kind = IT_MARK};
    const item_t term = {.kind = IT_TERM, .sym = sym};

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
