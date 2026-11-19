#include "parser_expr.h"

#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>

#include "lexer.h"
#include "parser_expr_internal.h"

/**
 * @file
 * @brief Precedencni analyza jednoho vyrazu, implementace kontraktu z
 *        parser_expr.h.
 *
 * Algoritmus je posunovo-redukcini z prednasky VIII. Na zasobniku stoji
 * terminaly, dosud nedokoncene E a znacky, ktere oddeluji handle. Kazdy krok
 * porovna terminal nejblize vrcholu zasobniku s aktualnim tokenem v tabulce
 * prec_table a podle jeji hodnoty posune, redukuje, nebo skonci chybou 2.
 *
 * Veskerou logiku nesou dve rucni tabulky, kod je jen prohledava:
 * - prec_table - kdy se posune a kdy se redukuje (docs/precedencni_tabulka.md)
 * - rules - na co se redukuje a jake AST z toho je (docs/pravidla_redukce.md)
 *
 * Chybove kody dle Spec 6, s. 18: 2 syntaxe, 99 alokace.
 */

/**
 * @brief Aktualni token analyzy, tedy ten, ktery jeste nezpracovala.
 *
 * TODO: po dopsani parser.c se oboji presune do sdileneho stavu parseru
 * (viz kontrakt v parser_expr.h)
 */
static token_t current;

/**
 * @brief Kod chyby, ktery po analyze vrati parse_expr_status().
 *
 * Nulu do nej dava parse_expr na svem zacatku, analyza do ni zapisuje
 * prubezne: 2 syntaxe, 99 alokace (Spec 6, s. 18).
 */
static int error_code;

/**
 * @brief Priznak, ze za dosud prectenymi tokeny jeste muze prijit operand.
 *
 * Podle nej se TOKEN_MINUS rozhodne jako unarni nebo binarni (#14): po
 * operandu a za ')' je vzdy binarni, jinde unarni. Nastavuje ho consume() a
 * bere ho map().
 */
static bool expect_operand;

/**
 * @brief Posun o jeden token dopredu a prehodit, jaky druh minusu cekame.
 *
 * O druhu minusu (#14) rozhoduje pouze predchozi token: po operandu a za ')'
 * muze nasledovat jen binarni, po operatoru ci '(' jen unarni. Lexer oba
 * druhy nerozlisuje, proto si je analyza pametuje sama.
 *
 * @param shifted symbol, ktery prave dosel na zasobnik, napr. SYM_ID
 *
 * **beware:** vola se az po uspesnem posunu: current prepise vzdy, takze by
 * pred nim selhani alokace posunulo vstup, zatimco zasobnik by zustal stejny.
 */
static void consume(sym_t shifted)
{
    expect_operand = !(shifted == SYM_ID || shifted == SYM_RPAR);
    current = lexer_next_token();
}

/**
 * @brief Precedencni tabulka: radek je terminal nejblize vrcholu zasobniku,
 *        sloupec je terminal, ktery je zrovna na vstupu.
 *
 * Hodnoty bunek: '<' posun se znackou, '>' redukce, '-' prazdna bunka a tedy
 * chyba 2, '=' posun bez znacky. Ten dela jedina pareja '(' ')': uzaviraci
 * zavorka se posune bez znacky, aby '( E )' zustalo jeden handle a uplatnilo
 * se pravidlo 2.
 *
 * Rukopis tabulky i vyklad bunek je v docs/precedencni_tabulka.md, poradi
 * radku i sloupcu je poradi sym_t. Prazdnych bunek je 31 a vsechny vedou ke
 * stejne chybe 2 (R1 v dokumentaci).
 *
 * **beware:** radek i sloupec SYM_UPLUS tu jsou proto, ze je ma i
 * dokumentace, ale map() do nich nikdy nesahne - unarni plus Specifikace
 * nepripousti.
 *
 * @see docs/precedencni_tabulka.md - odkud se berou hodnoty bunek
 */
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

/**
 * @brief Prava strana kazdeho pravidla, ocislovana podle
 *        docs/pravidla_redukce.md.
 *
 * Cislo pravidla neni jen kvuli dokumentaci: reduce() podle nej pozna, ktery
 * z konstruktoru AST ma volat. Kazdy radek ma za sebou poznamku s pravidlem
 * v inferencni notaci, takze se tabulka da cist stejne jako dokumentace.
 *
 * match_rule() prohledava v tomto poradi a vraci prvni shodu. Zadna dve
 * pravidla tu nemaji stejnou pravou stranu - lisi se delekou nebo terminalem
 * operatoru, a proto je od sebe oddelene i unarni a binarni minus.
 *
 * @see docs/pravidla_redukce.md - cislovani a vyznam pravidel
 */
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

/**
 * @brief Prida polozku na vrchol zasobniku, pri potrebe pole prealokuje.
 *
 * Prvni prirostek je 4 mista, pak se kapacita vzdy zdvojnasobi. Pri rustu se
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
 * @brief Nahledne na polozku nejvyssi, zasobnik zustava cely.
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
 * @brief Posune terminal na zasobnik a pod nej vlozi znacku handle.
 *
 * Znacka se podle prednasky VIII (s. 5) vlozi za nejvyssim terminalem, ne az
 * pred shiftovany symbol - diky tomu se do handle dostane i E, ktery nad tim
 * terminalem lezi. Lezi-li navrchu prave takove E, znacka jde pod nej.
 *
 * @param stack zasobnik, na ktery se posouva
 * @param sym terminal, ktery se posouva
 * @param token token, ktery za symem stal; od ted patri jeho retezec
 *              zasobniku
 * @return false jen kdyz selhala alokace; chybovy kod 99 prida az volajici
 *
 * **beware:** selha-li az druhy push, na zasobniku zustane lezet sama
 * znacka. Analyza v takovem pripade konci a uklizi vse, takze to nevadi -
 * neni to vsak stav, ze ktereho by se dalo pokracovat.
 *
 * @see docs/pravidla_redukce.md - trasovani, jak znacka meni podobu handle
 */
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

/**
 * @brief Prevede token na terminal precedencni tabulky.
 *
 * Vsechny druhy operandu (TOKEN_ID, TOKEN_INT_LIT, TOKEN_DOUBLE_LIT,
 * TOKEN_STRING_LIT) davaji tyz terminal SYM_ID: syntaxe mezi nimi
 * nerozlisuje, az leaf_from() z tokenu pozna, jaky uzel AST ma byt.
 *
 * @param token typ tokenu, ktery zrovna sedi na vstupu
 * @param expect_operand priznak, ze dosud prectene tokeny nemohly operand
 *        dokoncit - TOKEN_MINUS se pak tvari jako unarni SYM_UMINUS
 * @return terminal patricny tokenu, SYM_DOLLAR za vsechno, co operatorem
 *         vyrazu neni
 *
 * Parametr prekriva statickou promennou stejneho jmena: vsechna volani v
 * analyze ji predavaji prave tu, takze se funkce chova jako by ctela global.
 *
 * **beware:** default vraci SYM_DOLLAR i pro klicova slova, ';', novy radek
 * ci TOKEN_EOF, takze jakykoliv takovy token tvarove ukoncuje vyraz. Analyza
 * proto vyraz prijme i tam, kde teprve ma prijit oddelovac. Pravdivostni
 * literaly padaji do defaultu take, BOOLTHEN je zatim nema.
 */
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

/**
 * @brief Kod chyby naposledy bezici analyzy, kontrakt je v parser_expr.h.
 *
 * TODO: docasne, nez parser.c prevezme sdileny parser_status() (viz #36)
 *
 * @return 0 bez chyby, 2 syntaxe, 99 alokace (Spec 6, s. 18)
 */
int parse_expr_status(void)
{
    return error_code;
}

/**
 * @brief Najde znacku nejblize vrcholu zasobniku, tedy hranu handle.
 *
 * Znacka sama do handle nepatri, handle tvori az polozky nad ni - proto se
 * vysledek bere jako mez, ne jako prvni prvek handle.
 *
 * @param stack zasobnik, ve kterem se hleda
 * @return index znacky, za ktera handle zacina
 *
 * Redukce se spusti jen z bunek '>', ktere vzdy sedi nad posunutym
 * terminalem, a nad tim terminalem znacka vzdy je. Navrat 0 je pojistka pro
 * build bez assertionu, kde by jinak nasledovala redukce od spodu zasobniku.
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

    assert(false);
    return 0;
}

/**
 * @brief Najde pravidlo, jehoz prava strana odpovida handle.
 *
 * Handle je souvisla rada polozek mezi znackou a vrcholem zasobniku.
 * Neterminaly se porovnavaji jen na druh, terminaly i na symbol; protoze se
 * pravidla lisi delekou nebo terminalem, muze odpovidat nanejvys jedno.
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

/**
 * @brief Uvolni retezec, ktery k tokenu alokoval lexer.
 *
 * Retezec ma jen TOKEN_ID a TOKEN_STRING_LIT (lexer.h: lexer allocates /
 * parser frees), u ostatnich druhu je v attr jen hodnota a neni co vracet.
 *
 * @param token token, jehoz retezec se uvolnuje
 *
 * Hotove AST tim nic neprjde: uzel, ktery mel retezec uchovat, pracuje jen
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
 * @brief Postavi listovy uzel pro operand, pravidlo 1 (E -> i).
 *
 * Terminal i je v tabulce jeden symbol, v AST ale ctyri rozdilne listy, o
 * ktery jde rozhodne typ tokenu. Pravdivostni literaly sem patri az s
 * BOOLTHEN, dnes je map posila na SYM_DOLLAR.
 *
 * @param token token operandu, ktery redukovany terminal nesl
 * @return uzel v arene AST, NULL znamena chybu alokace - at uz kopie
 *         retezce, nebo uzlu
 *
 * **beware:** mimo ctyri druhy operandu se sem token dostane leda chybou v
 * map(); default proto jen asertuje a vraci NULL, coz by analyza bez
 * assertionu popsala chybou 99.
 *
 * @see docs/pravidla_redukce.md - pravidlo 1
 */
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

/**
 * @brief Postavi binarni operator, pravidla 3 az 12 (E -> E <op> E).
 *
 * Deset binarnich operatoru ma jeden tvar, staci jeden konstruktor. Operator
 * se bere z tokenu prostredniho terminalu, od nej je i pozice uzlu.
 *
 * @param handle prvni polozka handle, prave tri polozky
 * @return uzel N_BIN_OP v arene AST, NULL pri selhani alokace uzlu
 *
 * @see docs/pravidla_redukce.md - pravidla 3 az 12
 */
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

/**
 * @brief Postavi unarni minus, pravidlo 13 (E -> -u E).
 *
 * Pozici uzlu dava operator, aby pripadna chyba ukazala na minus a ne
 * doprostred operandu.
 *
 * @param handle prvni polozka handle, prave dve polozky
 * @return uzel N_UNARY_OP v arene AST, NULL pri selhani alokace uzlu
 *
 * @see docs/pravidla_redukce.md - pravidlo 13
 */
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

/**
 * @brief Redukce: vymeni handle mezi znackou a vrcholem zasobniku za E.
 *
 * find_mark rekne, kde pod handle lezi znacka, match_rule rekne, jake na nej
 * plati pravidlo. Podle jeho cisla se postavi AST: pravidlo 1 ma leaf_from,
 * 3 az 12 bin_from, 13 unary_from a pravidlo 2 - zavorky v AST stopu
 * nenechavaji, nesou ji uz tvarem uzlu, takze jen preda E uvnitr.
 *
 * Handle pak z zasobniku zmizi vcetne svych terminalu a jejich retezcu a
 * navrch se vrati E jako IT_NONTERM. AST o nic neprjde: co melo z tokenu
 * prezit, uz uzel ma ve vlastni kopii.
 *
 * @param stack zasobnik, ktery se redukuje
 * @return false pri chybe, error_code pak nese 2 (zadne pravidlo neodpovida)
 *         nebo 99 (selhala alokace uzlu ci zasobniku)
 *
 * **beware:** nez se handle ulozi jako E, pri chybe na zasobniku zustava a
 * uvolni ho az parse_expr_cleanup(); hotove podstromy mezitim ziji dal v
 * arene AST.
 *
 * @see docs/precedencni_tabulka.md - bunka '>', ktera redukci spusti
 * @see docs/pravidla_redukce.md - co ktere pravidlo da za AST
 */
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

    case 2: /* E -> ( E ): zavorky se v AST neobjevi, staci E uvnitr */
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

/**
 * @brief Uklizi po analyze: jeji zasobnik, tokeny na nem a pripadny lookahead.
 *
 * Vraci presne to, co do nej volajici da, takze kazda vetev analyzy muze
 * skoncit jednim returnem.
 *
 * @param stack zasobnik, ktery analyza pouzila; jeho pole tim zanika
 * @param result vysledek, ktery se ma vratit navrch, pri chybe NULL
 * @return presne result, mezitim se s nim nic nedeje
 *
 * Aktualni token uvolni jen tehdy, kdyz analyza selhala - pri uspechu patri
 * volajicimu jako lookahead (kontrakt v parser_expr.h). Uzly AST se tu
 * neuvolnuji, ziji v arene do ast_release_all().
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

    if (error_code != 0)
    {
        free_token(&current);
    }

    free(stack->items);
    return result;
}

/**
 * @brief Hlavni smycka analyzy: posun, redukce, ukoncovaci podminka.
 *
 * Zacina se na zarazce SYM_DOLLAR na dne zasobniku. Kazda iterace porovna
 * terminal nejblize vrcholu s aktualnim tokenem v prec_table: '<' posune se
 * znackou pres shift_with_mark, '=' posune bez znacky, '>' redukuje pres
 * reduce() a '-' je prazdna bunka, tedy chyba 2. Smycka bezi, dokud neni
 * '$' zaroven na vstupu i na vrcholu zasobniku (R3 v dokumentaci).
 *
 * @return koren AST vyrazu, pri chybe NULL; kod chyby vrati
 *         parse_expr_status(): 2 syntaxe, 99 alokace (Spec 6, s. 18)
 *
 * **beware:** kod 99 znamena alokaci, ale nastavi ho i necekana hodnota v
 * tabulce - tu vsak prec_table nemuze dat, sama nese jen '<', '>' a '-'.
 *
 * @see parser_expr.h - kontrakt, vlastnictvi tokenu a TODO (#36)
 */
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
