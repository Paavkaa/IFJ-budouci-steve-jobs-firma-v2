/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: Vojtech Tmej xtmejvo00, xpytlia00 - Adam Pytlik
*/

#include "parser_expr.h"
#include "parser_expr_internal.h"

#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/**
 * @file
 * @brief Precedencni analyza jednoho vyrazu, implementace kontraktu z
 *        parser_expr.h.
 *
 * Algoritmus je posunovo-redukcni z prednasky VIII. Na zasobniku stoji
 * terminaly, dosud nedokoncene E a znacky, ktere oddeluji handle. Kazdy krok
 * porovna terminal nejblize vrcholu zasobniku s aktualnim tokenem v tabulce
 * prec_table a podle jeji hodnoty posune, redukuje, nebo skonci chybou 2.
 * Operand (literal, identifikator s volanim, if-vyraz, interpolovany
 * retezec) se pri posunu naparsuje cely, tabulka ho vidi jako jeden terminal
 * i.
 *
 * Logiku nesou dve rucni tabulky, kod je jen prohledava:
 * - prec_table - kdy se posune a kdy se redukuje (docs/precedencni_tabulka.md)
 * - rules - na co se redukuje a jake AST z toho je (docs/pravidla_redukce.md)
 *
 * Chybove kody dle Spec 6, s. 18: 2 syntaxe, 99 alokace.
 */

/* clang-format off */
/*                    +u  -u  !   *   /   +   -   <   <=  >   >=  ==  !=  &&  ||  (   )   i   $  */
static const char prec_table[SYM_COUNT][SYM_COUNT + 1] = {
    /* +u  */ {'<', '<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* -u  */ {'<', '<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* !   */ {'<', '<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* *   */ {'<', '<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* /   */ {'<', '<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* +   */ {'<', '<', '<', '<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* -   */ {'<', '<', '<', '<', '<', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* <   */ {'<', '<', '<', '<', '<', '<', '<', '-', '-', '-', '-', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* <=  */ {'<', '<', '<', '<', '<', '<', '<', '-', '-', '-', '-', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* >   */ {'<', '<', '<', '<', '<', '<', '<', '-', '-', '-', '-', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* >=  */ {'<', '<', '<', '<', '<', '<', '<', '-', '-', '-', '-', '>', '>', '>', '>', '<', '>', '<', '>'},
    /* ==  */ {'<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '-', '-', '>', '>', '<', '>', '<', '>'},
    /* !=  */ {'<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '-', '-', '>', '>', '<', '>', '<', '>'},
    /* &&  */ {'<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '>', '>', '<', '>', '<', '>'},
    /* ||  */ {'<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '>', '<', '>', '<', '>'},
    /* (   */ {'<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '=', '<', '-'},
    /* )   */ {'-', '-', '-', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '-', '>', '-', '>'},
    /* i   */ {'-', '-', '-', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '>', '-', '>', '-', '>'},
    /* $   */ {'<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '<', '-', '<', '-'}
};
/* clang-format on */

/* clang-format off */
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
    {14, 2, {{IT_TERM, SYM_NOT}, {IT_NONTERM, 0}}}, /* E -> ! E (BOOLTHEN) */
    {15, 3, {{IT_NONTERM, 0}, {IT_TERM, SYM_AND}, {IT_NONTERM, 0}}}, /* E -> E && E (BOOLTHEN) */
    {16, 3, {{IT_NONTERM, 0}, {IT_TERM, SYM_OR}, {IT_NONTERM, 0}}}, /* E -> E || E (BOOLTHEN) */
    {17, 2, {{IT_TERM, SYM_LPAR}, {IT_TERM, SYM_RPAR}}}, /* E -> ( ) : the Unit literal */
};
/* clang-format on */

/**
 * @brief Prida polozku na vrchol zasobniku, pri potrebe pole prealokuje.
 *
 * Prvni prirustek je 4 mista, pak se kapacita vzdy zdvojnasobi. Pri rustu se
 * pole muze prestehovat, proto se po polozkach chodi jen pomoci indexu:
 * zadna funkce nedrzi ukazatel do items z predchoziho volani.
 *
 * @param stack zasobnik, do ktereho se uklada
 * @param item polozka, ktera se ulozi za dosavadni
 * @return false jen kdyz selhala alokace
 *
 * **beware:** pri selhani alokace zustava zasobnik nedotceny - realloc
 * puvodni pole nenecha zmizet a do len se nesahlo, takze obsah i cap plati
 * dal.
 */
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

/**
 * @brief Odebere polozku z vrcholu zasobniku a vrati ji.
 *
 * @param stack zasobnik, ktery se zkrati
 * @return polozka, ktera dosud lezela navrchu
 *
 * Nic z jejiho obsahu neuvolnuje: za retezec uvnitr tokenu rusi volajici,
 * vetsinou free_token(). Prazdny zasobnik jen asertuje, ve buildu bez
 * assertionu by se cetlo mimo pole.
 */
static item_t pop(stack_t* stack)
{
    assert(stack->len > 0);

    item_t item = stack->items[stack->len - 1];
    stack->len--;

    return item;
}

/**
 * @brief Nahledne na nejvyssi polozku, zasobnik zustava cely.
 *
 * @param stack zasobnik, ktery se jen cte
 * @return polozka, ktera je zrovna navrchu
 *
 * Stejna pojistka jako u pop(): prazdny zasobnik jen asertuje.
 */
static item_t top(const stack_t* stack)
{
    assert(stack->len > 0);

    return stack->items[stack->len - 1];
}

/**
 * @brief Najde terminal nejblize vrcholu zasobniku, tedy radek tabulky.
 *
 * Neterminaly a znacky se preskakuji: precedencni tabulka ma platny radek
 * jen pro terminaly a handle se vzdy tvori az nad nejvyssim terminalem.
 *
 * @param stack zasobnik, ve kterem se hleda
 * @return kopie polozky s nejvyssim terminalem
 *
 * Na dne zasobniku stoji zarazka SYM_DOLLAR, takze terminal existuje vzdy;
 * assertion je pojistka pro pripad, ze by nekdo volal na prazdnem zasobniku.
 */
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

/**
 * @brief Inserts a handle mark right after the terminal nearest the stack
 *        top.
 *
 * A nonterminal already above that terminal stays above the new mark and is
 * part of the next handle.
 *
 * @return false only when the allocation failed
 */
static bool insert_mark(stack_t* stack)
{
    const item_t mark = {.kind = IT_MARK};

    if (top(stack).kind == IT_TERM)
    {
        return push(stack, mark);
    }

    const item_t above = pop(stack);
    const bool ok = push(stack, mark) && push(stack, above);
    return ok;
}

/**
 * @brief Uvolni retezec, ktery k tokenu alokoval lexer.
 *
 * Retezec ma jen TOKEN_ID a TOKEN_STRING_LIT (lexer.h: lexer allocates /
 * parser frees), u ostatnich druhu je v attr jen hodnota a neni co vracet.
 *
 * @param token token, jehoz retezec se uvolnuje
 *
 * Hotove AST tim o nic neprijde: uzel, ktery mel retezec uchovat, pracuje jen
 * s kopii z ast_strdup().
 */
static void free_token(const token_t* token)
{
    if (token->type == TOKEN_ID || token->type == TOKEN_STRING_LIT)
    {
        free(token->attr.str);
    }
}

/**
 * @brief Postavi listovy uzel pro literal, pravidlo 1 (E -> i).
 *
 * Terminal i je v tabulce jeden symbol, v AST ale nekolik rozdilnych listu;
 * o ktery jde, rozhodne typ tokenu.
 *
 * @param p parser, do ktereho se pri chybe zapise kod
 * @param token token operandu
 * @return uzel v arene AST, NULL pri chybe: 2 pro token, ktery listem byt
 *         nemuze, 99 pri selhani alokace
 *
 * @see docs/pravidla_redukce.md - pravidlo 1
 */
static Node* leaf_from(Parser* p, const token_t* token)
{
    NodeKind kind;

    switch (token->type)
    {
    case TOKEN_ID:
        kind = N_IDENT;
        break;
    case TOKEN_INT_LIT:
        kind = N_INT_LIT;
        break;
    case TOKEN_DOUBLE_LIT:
        kind = N_DOUBLE_LIT;
        break;
    case TOKEN_STRING_LIT:
        kind = N_STRING_LIT;
        break;
    case TOKEN_TRUE_LIT:
    case TOKEN_FALSE_LIT:
        kind = N_BOOL_LIT;
        break;
    default:
        parser_set_error(p, 2);
        return NULL;
    }

    char* text = NULL;
    if (kind == N_IDENT || kind == N_STRING_LIT)
    {
        text = ast_strdup(token->attr.str);
        if (text == NULL)
        {
            parser_set_error(p, 99);
            return NULL;
        }
    }

    Node* node = parser_make_node(p, kind, (Pos){token->line, token->col});
    if (node == NULL)
    {
        return NULL;
    }

    switch (kind)
    {
    case N_IDENT:
        node->ident.name = text;
        break;
    case N_STRING_LIT:
        node->string_lit.value = text;
        break;
    case N_INT_LIT:
        node->int_lit.value = token->attr.int_val;
        break;
    case N_DOUBLE_LIT:
        node->double_lit.value = token->attr.dbl_val;
        break;
    case N_BOOL_LIT:
        node->bool_lit.value = token->type == TOKEN_TRUE_LIT;
        break;
    default:
        assert(false);
        break;
    }

    return node;
}

/**
 * @brief Postavi binarni operator, pravidla 3 az 12, 15 a 16 (E -> E op E).
 *
 * Binarni operator ma jeden tvar, staci jeden konstruktor. Operator se bere
 * z tokenu prostredniho terminalu, od nej je i pozice uzlu.
 *
 * @param p parser, ktery uzel alokuje
 * @param handle prvni polozka handle, prave tri polozky
 * @return uzel N_BIN_OP v arene AST, NULL pri selhani alokace uzlu
 *
 * @see docs/pravidla_redukce.md - pravidla 3 az 12, 15 a 16
 */
static Node* bin_from(Parser* p, const item_t* handle)
{
    const token_t* op = &handle[1].token;

    Node* node = parser_make_node(p, N_BIN_OP, (Pos){op->line, op->col});
    if (node == NULL)
    {
        return NULL;
    }

    node->bin_op.op = op->type;
    node->bin_op.lhs = handle[0].node;
    node->bin_op.rhs = handle[2].node;

    return node;
}

/**
 * @brief Postavi unarni operator, pravidla 13 a 14 (E -> -u E, E -> ! E).
 *
 * Pozici uzlu dava operator, aby pripadna chyba ukazala na nej a ne
 * doprostred operandu.
 *
 * @param p parser, ktery uzel alokuje
 * @param handle prvni polozka handle, prave dve polozky
 * @return uzel N_UNARY_OP v arene AST, NULL pri selhani alokace uzlu
 *
 * @see docs/pravidla_redukce.md - pravidla 13 a 14
 */
static Node* unary_from(Parser* p, const item_t* handle)
{
    const token_t* op = &handle[0].token;

    Node* node = parser_make_node(p, N_UNARY_OP, (Pos){op->line, op->col});
    if (node == NULL)
    {
        return NULL;
    }

    node->unary_op.op = op->type;
    node->unary_op.operand = handle[1].node;

    return node;
}

/**
 * @brief Postavi literal hodnoty Unit, pravidlo 17 (E -> ( )).
 *
 * AST nema vlastni druh uzlu, takze je to N_IDENT se jmenem
 * UNIT_LITERAL_NAME.
 *
 * @return uzel v arene AST, NULL pri selhani alokace
 */
static Node* unit_from(Parser* p, const item_t* handle)
{
    Node* node = parser_make_node(
        p, N_IDENT, (Pos){handle[0].token.line, handle[0].token.col});
    if (node == NULL)
    {
        return NULL;
    }

    node->ident.name = ast_strdup(UNIT_LITERAL_NAME);
    if (node->ident.name == NULL)
    {
        parser_set_error(p, 99);
        return NULL;
    }

    return node;
}

/**
 * @brief Najde znacku nejblize vrcholu zasobniku, tedy hranu handle.
 *
 * Znacka sama do handle nepatri, handle tvori az polozky nad ni - proto se
 * vysledek bere jako mez, ne jako prvni prvek handle.
 *
 * @param stack zasobnik, ve kterem se hleda
 * @return index znacky, za kterou handle zacina; stack->len, kdyz na
 *         zasobniku zadna neni (reduce() to hlasi jako chybu 2)
 */
static size_t find_mark(const stack_t* stack)
{
    for (size_t i = stack->len; i > 0; i--)
    {
        if (stack->items[i - 1].kind == IT_MARK)
        {
            return i - 1;
        }
    }

    return stack->len;
}

/**
 * @brief Najde pravidlo, jehoz prava strana odpovida handle.
 *
 * Handle je souvisla rada polozek mezi znackou a vrcholem zasobniku.
 * Neterminaly se porovnavaji jen na druh, terminaly i na symbol; protoze se
 * pravidla lisi delkou nebo terminalem, muze odpovidat nanejvys jedno.
 * Nad tri ani neprohledava, zadne pravidlo tak dlouhou stranu nema.
 *
 * @param handle prvni polozka handle, tedy polozka za znackou
 * @param len pocet polozek handle
 * @return pravidlo, ktere handle odpovida, NULL pokud zadne (chyba 2)
 *
 * @see docs/pravidla_redukce.md - pravidla, ktera se tu prohledavaji
 */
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
            if (handle[i].kind != want->kind ||
                (want->kind == IT_TERM && handle[i].sym != want->sym))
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

static Node* parse_members(Parser* p, Node* expr);

/**
 * @brief Redukce: vymeni handle mezi znackou a vrcholem zasobniku za E.
 *
 * find_mark rekne, kde pod handle lezi znacka, match_rule rekne, jake na nej
 * plati pravidlo. Podle jeho cisla se postavi AST: pravidlo 1 jen prevezme
 * operand, ktery shift() naparsoval cely, 3 az 12, 15 a 16 bin_from, 13 a 14
 * unary_from, 17 unit_from a pravidlo 2 - zavorky v AST stopu nenechavaji,
 * nesou ji uz tvarem uzlu, takze jen preda E uvnitr.
 *
 * Handle pak ze zasobniku zmizi vcetne svych terminalu a jejich retezcu a
 * navrch se vrati E jako IT_NONTERM.
 *
 * @param p parser, do ktereho se zapise kod chyby
 * @param stack zasobnik, ktery se redukuje
 * @return false pri chybe, p->code pak nese 2 (zadna znacka nebo zadne
 *         pravidlo, vcetne '+u E') nebo 99 (selhala alokace uzlu ci
 *         zasobniku)
 *
 * **beware:** nez se handle ulozi jako E, pri chybe na zasobniku zustava a
 * uvolni ho az parse_expr_cleanup(); hotove podstromy mezitim ziji dal v
 * arene AST.
 *
 * @see docs/precedencni_tabulka.md - bunka '>', ktera redukci spusti
 * @see docs/pravidla_redukce.md - co ktere pravidlo da za AST
 */
static bool reduce(Parser* p, stack_t* stack)
{
    const size_t mark = find_mark(stack);
    if (mark >= stack->len)
    {
        parser_set_error(p, 2);
        return false;
    }
    const size_t len = stack->len - mark - 1;

    const rule_t* rule = match_rule(&stack->items[mark + 1], len);
    if (rule == NULL)
    {
        /* Includes '+u E': unary plus is optional and has no rule,
        so it fails here like any other missing handle. */
        parser_set_error(p, 2);
        return false;
    }

    const item_t* handle = &stack->items[mark + 1];
    Node* built = NULL;

    switch (rule->number)
    {
    case 1: /* E -> i */
        /* An operand is already parsed when it is shifted, so that calls,
           member chains and if-expressions stay whole operands */
        built = handle[0].node;
        break;

    case 2: /* E -> ( E ): zavorky v AST stopu nenechavaji, nesou ji uz tvarem
             */
        built = handle[1].node;
        break;

    case 3:
    case 4:
    case 5:
    case 6:
    case 7: /* E -> E <op> E */
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 15:
    case 16:
        built = bin_from(p, handle);
        break;

    case 13: /* E -> -u E */
    case 14: /* E -> ! E */
        built = unary_from(p, handle);
        break;

    case 17: /* E -> ( ) */
        built = unit_from(p, handle);
        break;

    default:
        assert(false);
        break;
    }

    if (built == NULL)
    {
        if (p->code == 0)
            parser_set_error(p, 99);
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
        parser_set_error(p, 99);
        return false;
    }

    return true;
}

/**
 * @brief Uklidi po analyze: jeji zasobnik a retezce tokenu na nem.
 *
 * Vraci presne to, co do nej volajici da, takze kazda vetev analyzy muze
 * skoncit jednim returnem. Uzly AST se tu neuvolnuji, ziji v arene do
 * ast_release_all().
 *
 * @param stack zasobnik, ktery analyza pouzila; jeho pole tim zanika
 * @param result vysledek, ktery se ma vratit navrch, pri chybe NULL
 * @return presne result
 */
static Node* parse_expr_cleanup(stack_t* stack, Node* result)
{
    for (size_t i = 0; i < stack->len; i++)
    {
        if (stack->items[i].kind == IT_TERM)
        {
            free_token(&stack->items[i].token);
        }
    }

    free(stack->items);
    return result;
}

/**
 * @brief Parses a single parenthesized argument list:
 *        '(' [ expr (',' expr)* [','] ] ')'
 *
 * Enforces multiline-only trailing commas (comma.line < rpar.line).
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

static Node* parse_atom(Parser* p);

/**
 * @brief Parses an interpolated string (#146).
 *
 * The lexer hands over its text as TOKEN_STRING_LIT, $id as TOKEN_ID and
 * ${...} as an ordinary expression between TOKEN_INTERP_EXPR_BEGIN and
 * TOKEN_INTERP_EXPR_END (lexer.h), so text and $id are atoms and ${...} is a
 * whole expression of its own. Nothing is evaluated or converted here, the
 * parts only go into N_INTERP in source order.
 */
static Node* parse_interp(Parser* p)
{
    token_t begin = parser_consume(p);
    Pos pos = {begin.line, begin.col};
    Node* node = parser_make_node(p, N_INTERP, pos);
    if (node == NULL)
        return NULL;

    ExprContext expr_ctx = {false, false, false};
    for (;;)
    {
        token_t tok = parser_peek(p, 0);
        if (p->code != 0)
            return NULL;

        Node* part;
        switch (tok.type)
        {
        case TOKEN_INTERP_END:
            parser_consume(p);
            return node;

        case TOKEN_STRING_LIT:
        case TOKEN_ID:
            /* the lexer never puts '(' right after $id, so an identifier is
               never taken for a call here */
            part = parse_atom(p);
            break;

        case TOKEN_INTERP_EXPR_BEGIN:
            parser_consume(p);
            part = parser_parse_expr(p, expr_ctx);
            if (part != NULL && !parser_expect(p, TOKEN_INTERP_EXPR_END, NULL))
                return NULL;
            break;

        default:
            parser_set_error(p, 2);
            return NULL;
        }

        if (part == NULL)
            return NULL;
        list_append(&node->interp.parts, part);
    }
}

/**
 * @brief Parses one atom: a literal, an identifier (with its argument
 *        groups), an interpolated string or a structural if-expression.
 *
 * Parentheses are not atoms here - the precedence analysis shifts them as
 * terminals of the table.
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
        tok = parser_consume(p);
        return leaf_from(p, &tok);

    case TOKEN_DOUBLE_LIT:
        tok = parser_consume(p);
        return leaf_from(p, &tok);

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

    case TOKEN_INTERP_BEGIN:
        return parse_interp(p);

    default:
        parser_set_error(p, 2);
        return NULL;
    }
}

/*
 * AI refactor:
 *   prompt: "Move postfix '.member' and chained '(...)' call parsing
 *   into parse_members so both atoms and parenthesized expressions
 *   can share it."
 */

/**
 * @brief Attaches the postfix chain of '.member' and '(...)' argument groups
 *        that follows an operand ('x.length', 'x.plus(12)', 'x.foo()(1)').
 */
static Node* parse_members(Parser* p, Node* expr)
{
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

/** @brief Parses one operand: an atom followed by its postfix member chain. */
static Node* parse_operand(Parser* p)
{
    Node* atom = parse_atom(p);
    if (atom == NULL)
        return NULL;
    return parse_members(p, atom);
}

/**
 * @brief Maps the token at the current position to its terminal of the table.
 *
 * @param at_end set when the expression is complete here and the token
 *               belongs to the caller (a statement terminator, a closing
 *               parenthesis this expression did not open, or a contextual
 *               for-head keyword)
 * @param out    the terminal to use, SYM_DOLLAR when at_end is true
 * @return false with error 2 for a token that can neither continue nor end
 *         an expression
 */
static bool classify(Parser* p, ExprContext ctx, bool after_operand,
                     size_t open_parens, bool* at_end, sym_t* out)
{
    token_t tok = parser_peek(p, 0);
    *at_end = false;
    *out = SYM_DOLLAR;

    /*
    An operand that ended in a block (a branch body of an if-expression) has
    just consumed the closing DEDENT, and the lexer emits no NEWLINE between
    that DEDENT and the next token. The expression is complete at that point:
    the token after it belongs to the enclosing construct, be it a statement
    keyword, another operand or an operator. Blocks cannot start inside
    brackets, so this can only happen at the top level of an expression.
    */
    if (after_operand && p->last_consumed_dedent && open_parens == 0)
    {
        *at_end = true;
        return true;
    }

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
    case TOKEN_INTERP_EXPR_END: /* the '}' of ${...}, parse_interp's */
        *at_end = true;
        return true;

    case TOKEN_RPAR:
        /* A ')' closes a parenthesis of this expression only, any other one
           terminates the expression for its caller */
        if (open_parens == 0)
        {
            *at_end = true;
            return true;
        }
        *out = SYM_RPAR;
        return true;

    case TOKEN_LPAR:
        *out = SYM_LPAR;
        return true;

    case TOKEN_ID:
        /* "to"/"until"/"by" are ordinary identifiers unless the expression
           is already complete */
        if (after_operand && tok.attr.str != NULL && ctx.stop_at_range_op &&
            (strcmp(tok.attr.str, "to") == 0 ||
             strcmp(tok.attr.str, "until") == 0))
        {
            *at_end = true;
            return true;
        }
        if (after_operand && tok.attr.str != NULL && ctx.stop_at_by &&
            strcmp(tok.attr.str, "by") == 0)
        {
            *at_end = true;
            return true;
        }
        *out = SYM_ID;
        return true;

    case TOKEN_INT_LIT:
    case TOKEN_DOUBLE_LIT:
    case TOKEN_STRING_LIT:
    case TOKEN_TRUE_LIT:
    case TOKEN_FALSE_LIT:
    case TOKEN_INTERP_BEGIN: /* the whole s"..." is one operand */
        *out = SYM_ID;
        return true;

    case TOKEN_IF:
        /* After a complete operand an 'if' opens the next guard of a for-head,
           elsewhere it is an if-expression operand */
        if (after_operand && ctx.stop_at_if)
        {
            *at_end = true;
            return true;
        }
        *out = SYM_ID;
        return true;

    /* The lexer does not separate unary from binary +/- (lexer.h), the last
       shifted terminal of this expression decides */
    case TOKEN_PLUS:
        *out = after_operand ? SYM_PLUS : SYM_UPLUS;
        return true;
    case TOKEN_MINUS:
        *out = after_operand ? SYM_MINUS : SYM_UMINUS;
        return true;
    case TOKEN_NOT:
        *out = SYM_NOT;
        return true;
    case TOKEN_MUL:
        *out = SYM_MUL;
        return true;
    case TOKEN_DIV:
        *out = SYM_DIV;
        return true;
    case TOKEN_LT:
        *out = SYM_LT;
        return true;
    case TOKEN_LEQ:
        *out = SYM_LEQ;
        return true;
    case TOKEN_GT:
        *out = SYM_GT;
        return true;
    case TOKEN_GEQ:
        *out = SYM_GEQ;
        return true;
    case TOKEN_EQ:
        *out = SYM_EQ;
        return true;
    case TOKEN_NEQ:
        *out = SYM_NEQ;
        return true;
    case TOKEN_AND:
        *out = SYM_AND;
        return true;
    case TOKEN_OR:
        *out = SYM_OR;
        return true;

    default:
        parser_set_error(p, 2);
        return false;
    }
}

/**
 * @brief Shifts one terminal: an operand is parsed in full, an operator is
 *        consumed.
 */
static bool shift(Parser* p, stack_t* stack, sym_t shifted, size_t* open_parens)
{
    if (shifted == SYM_ID)
    {
        Node* operand = parse_operand(p);
        if (operand == NULL)
            return false;
        const item_t item = {.kind = IT_TERM, .sym = SYM_ID, .node = operand};
        return push(stack, item);
    }

    token_t tok = parser_consume(p);
    const item_t item = {.kind = IT_TERM, .sym = shifted, .token = tok};

    if (shifted == SYM_LPAR)
    {
        (*open_parens)++;
    }
    else if (shifted == SYM_RPAR && *open_parens > 0)
    {
        (*open_parens)--;
    }

    return push(stack, item);
}

/*
 * AI review:
 *   prompt: "Check postfix '.member' chains after ')' like
 *   (a + b).toString so only the parenthesized handle reduces."
 */

/**
 * Precedence syntactic analysis of one expression (Zadani 2.2, p.4). The
 * stack starts with $, the table decides shift/reduce against the current
 * token, and a '>' reduces the handle above the topmost mark. The expression
 * is accepted when the stack holds $ and exactly one E and the next token
 * belongs to the caller.
 */
Node* parser_parse_expr(Parser* p, ExprContext ctx)
{
    stack_t stack = {0};
    Node* result = NULL;
    bool expect_operand = true;
    size_t open_parens = 0;

    const item_t bottom = {
        .kind = IT_TERM, .sym = SYM_DOLLAR, .token = {.type = TOKEN_COUNT}};

    if (!push(&stack, bottom))
    {
        parser_set_error(p, 99);
        return parse_expr_cleanup(&stack, NULL);
    }

    for (;;)
    {
        if (p->code != 0)
        {
            return parse_expr_cleanup(&stack, NULL);
        }

        /*
        A member chain on a parenthesized operand: '(a + b).toString',
        '1 + ("ab").length' and '(("ab").length)'. The dot is not a terminal of
        the table, so it is handled here, right after the ')' that closes the
        operand: only that '( E )' (or the Unit '()') is reduced, the chain is
        attached to the resulting E and the E stays an operand of whatever
        surrounds it (#193). Rule 2 leaves no node for the parentheses, which
        is why this cannot live in parse_operand() - that one only ever sees an
        atom.
        */
        if (!expect_operand && parser_peek(p, 0).type == TOKEN_DOT)
        {
            if (top(&stack).kind != IT_TERM || top(&stack).sym != SYM_RPAR)
            {
                parser_set_error(p, 2);
                return parse_expr_cleanup(&stack, NULL);
            }
            if (!reduce(p, &stack))
                return parse_expr_cleanup(&stack, NULL);
            Node* receiver = parse_members(p, top(&stack).node);
            if (receiver == NULL)
                return parse_expr_cleanup(&stack, NULL);
            stack.items[stack.len - 1].node = receiver;
            continue;
        }

        bool at_end;
        sym_t shifted;
        if (!classify(p, ctx, !expect_operand, open_parens, &at_end, &shifted))
        {
            return parse_expr_cleanup(&stack, NULL);
        }

        const sym_t highest = highest_terminal(&stack).sym;

        if (at_end)
        {
            /* The expression is over where the caller expects it to be, so
               every handle still on the stack is reduced now, an operator
               left waiting for its operand ('a +') has no rule and fails */
            while (highest_terminal(&stack).sym != SYM_DOLLAR)
            {
                if (!reduce(p, &stack))
                    return parse_expr_cleanup(&stack, NULL);
            }

            if (stack.len != 2 || top(&stack).kind != IT_NONTERM)
            {
                parser_set_error(p, 2);
                return parse_expr_cleanup(&stack, NULL);
            }
            result = top(&stack).node;
            return parse_expr_cleanup(&stack, result);
        }

        switch (prec_table[highest][shifted])
        {
        case '=':
            if (!shift(p, &stack, shifted, &open_parens))
                return parse_expr_cleanup(&stack, NULL);
            expect_operand = !(shifted == SYM_ID || shifted == SYM_RPAR);
            break;

        case '<':
            if (!insert_mark(&stack) ||
                !shift(p, &stack, shifted, &open_parens))
                return parse_expr_cleanup(&stack, NULL);
            expect_operand = !(shifted == SYM_ID || shifted == SYM_RPAR);
            break;

        case '>':
            if (!reduce(p, &stack))
                return parse_expr_cleanup(&stack, NULL);
            break;

        case '-':
            /* Empty cell: a construct the grammar does not allow. R1 of
               docs/precedencni_tabulka.md - every empty cell is error 2. */
            parser_set_error(p, 2);
            return parse_expr_cleanup(&stack, NULL);

        default:
            assert(false);
            parser_set_error(p, 99);
            return parse_expr_cleanup(&stack, NULL);
        }
    }
}

/**
 * Returns true when the token can begin an expression, the structural parser
 * uses it to decide whether a line or block continues.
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
    case TOKEN_INTERP_BEGIN:
        return true;
    default:
        return false;
    }
}

/** Result of the last parse_expr() call, for the one-shot entry below */
static int one_shot_status;

/**
 * Parses exactly one expression from the current lexer position for callers
 * that hold no Parser of their own (the unit tests of the expression core).
 * The expression must be followed by a line end, so an input holding more
 * than one expression is still a syntax error.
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

/** Error code of the last parse_expr(): 0, 2 (syntax) or 99 (internal) */
int parse_expr_status(void)
{
    return one_shot_status;
}
