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

/* Pravidlo 1: terminal i je v tabulce jeden symbol, v AST ale ctyri rozdilne
   listy, o ktery jde rozhodne typ tokenu. Pravdivostni literaly sem patri az
   s BOOLTHEN, dnes je map posila na SYM_DOLLAR. NULL znamena chybu alokace. */
static Node* leaf_from(const token_t* token)
{
    NodeKind kind;

    switch (token->type)
    {
    case TOKEN_ID: kind = N_IDENT; break;
    case TOKEN_INT_LIT: kind = N_INT_LIT; break;
    case TOKEN_DOUBLE_LIT: kind = N_DOUBLE_LIT; break;
    case TOKEN_STRING_LIT: kind = N_STRING_LIT; break;
    default:
        assert(false);
        return NULL;
    }

    char* text = NULL;
    if (kind == N_IDENT || kind == N_STRING_LIT)
    {
        text = ast_strdup(token->attr.str);
        if (text == NULL)
        {
            return NULL;
        }
    }

    Node* node = ast_new(kind, token->line, token->col);
    if (node == NULL)
    {
        return NULL;
    }

    switch (kind)
    {
    case N_IDENT: node->ident.name = text; break;
    case N_STRING_LIT: node->string_lit.value = text; break;
    case N_INT_LIT: node->int_lit.value = token->attr.int_val; break;
    case N_DOUBLE_LIT: node->double_lit.value = token->attr.dbl_val; break;
    default:
        assert(false);
        break;
    }

    return node;
}

/* Pravidla 3 az 12: deset binarnich operatoru ma jeden tvar. Operator se bere
   z tokenu prostredniho terminalu. */
static Node* bin_from(const item_t* handle)
{
    const token_t* op = &handle[1].token;

    Node* node = ast_new(N_BIN_OP, op->line, op->col);
    if (node == NULL)
    {
        return NULL;
    }

    node->bin_op.op = op->type;
    node->bin_op.lhs = handle[0].node;
    node->bin_op.rhs = handle[2].node;

    return node;
}

/* Pravidlo 13: unarni minus. Pozici uzlu dava operator, aby pripadna chyba
   ukazala na minus a ne doprostred operandu. */
static Node* unary_from(const item_t* handle)
{
    const token_t* op = &handle[0].token;

    Node* node = ast_new(N_UNARY_OP, op->line, op->col);
    if (node == NULL)
    {
        return NULL;
    }

    node->unary_op.op = op->type;
    node->unary_op.operand = handle[1].node;

    return node;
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

    const item_t* handle = &stack->items[mark + 1];
    Node* built = NULL;

    switch (rule->number)
    {
    case 1: /* E -> i */
        built = leaf_from(&handle[0].token);
        break;

    case 2: /* E -> ( E ): zavorky v AST stopu nenechavaji, nesou ji uz tvarem */
        built = handle[1].node;
        break;

    case 3: case 4: case 5: case 6: case 7: /* E -> E <op> E */
    case 8: case 9: case 10: case 11: case 12:
        built = bin_from(handle);
        break;

    case 13: /* E -> -u E */
        built = unary_from(handle);
        break;

    default:
        assert(false);
        break;
    }

    if (built == NULL)
    {
        error_code = 99;
        return false;
    }

    for (size_t i = mark + 1; i < stack->len; i++)
    {
        /* Co z tokenu mel uzel vzit, uz vzal vcetne kopie retezce */
        if (stack->items[i].kind == IT_TERM)
        {
            free_token(&stack->items[i].token);
        }
    }

    stack->len = mark;
    if (!push(stack, (item_t){.kind = IT_NONTERM, .node = built}))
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

    /* Pojistka z R3 (docs/precedencni_tabulka.md): na zasobniku ma stat
       zarazka a presne jedno E, jinak nemame z ceho vzit koren vyrazu. */

    if (stack.len != 2 || top(&stack).kind != IT_NONTERM)
    {
        error_code = 2;
        return parse_expr_cleanup(&stack, NULL);
    }

    result = top(&stack).node;
    return parse_expr_cleanup(&stack, result);
}
