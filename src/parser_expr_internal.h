/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: Vojtech Tmej xtmejvo00
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_INTERNAL_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_INTERNAL_H
#include <stddef.h>
#include "ast.h"

/**
 * @file
 * @brief Typy zasobniku a redukcniho automatu, ktere zna jen parser_expr.c.
 *
 * Soukroma hlava modulu: smi ji zahrnout pouze parser_expr.c. Volajici
 * zustavaji u verejneho kontraktu v parser_expr.h, zadny z techto typu
 * neprochazi ven.
 */

/**
 * @brief Druhy polozek zasobniku precedencni analyzy.
 *
 * IT_MARK je znacka z prednasky VIII (s. 5): na zasobniku oddeluje handle,
 * ktery se tvori nad nejvyssim terminalem.
 *
 * @see docs/pravidla_redukce.md - trasovani handle pomoci znacky
 */
typedef enum
{
    IT_TERM,    /**< terminal tabulky, vyznam ma sym a token */
    IT_NONTERM, /**< dosud nedokoncene E, vyznam ma node */
    IT_MARK     /**< znacka handle, bez dalsich udaju */
} item_kind_t;

/**
 * @brief Terminaly precedencni tabulky.
 *
 * Poradi hodnot neni nahodile: je to soucasne poradi radku i sloupcu tabulky
 * prec_table v parser_expr.c i tabulky v docs/precedencni_tabulka.md. Menit
 * se muze jen ve vsech trech mistech najednou.
 *
 * SYM_ID je jeden terminal pro vsechny druhy operandu, SYM_DOLLAR znaci
 * konec vyrazu, ktery na vstupu zadny token nema.
 *
 * **beware:** SYM_UPLUS v tabulce je, ale map() ho nikdy nevrati -
 * Specifikace 4 (pozn. 2, s. 8) unarni plus nepodporuje, protoze
 * docs/pravidla_redukce.md k nemu nemaji zadne pravidlo.
 */
typedef enum
{
    SYM_UPLUS, SYM_UMINUS,
    SYM_MUL, SYM_DIV,
    SYM_PLUS, SYM_MINUS,
    SYM_LT, SYM_LEQ, SYM_GT, SYM_GEQ,
    SYM_EQ, SYM_NEQ,
    SYM_LPAR, SYM_RPAR,
    SYM_ID,
    SYM_DOLLAR,
    SYM_COUNT /**< za poslednim terminalem, udava pocet terminalu */
} sym_t;

/**
 * @brief Jedna polozka zasobniku: terminal, nedokoncene E, nebo znacka.
 *
 * Jaky vyznam ma ktery udaj, urcuje kind; zbytek polozky je vyplneny nahodne.
 *
 * **beware:** u IT_TERM nese token odkaz na retezec, ktery alokoval lexer
 * (TOKEN_ID, TOKEN_STRING_LIT). Od posunu ho vlastni zasobnik a uvolnuje ho
 * free_token(), takze dvakrat zkopirovana polozka znamena dvakrat uvolneny
 * retezec.
 */
typedef struct
{
    item_kind_t kind; /**< jaky je to druh polozky */
    sym_t sym;        /**< terminal, jen u IT_TERM */
    token_t token;    /**< token za terminal, jen u IT_TERM */
    Node *node;       /**< podstrom E, jen u IT_NONTERM */
} item_t;

/**
 * @brief Zasobnik analyzy, dynamicke pole polozek.
 *
 * @see push v parser_expr.c - jedine misto, kde pole roste
 */
typedef struct
{
    item_t *items; /**< alokovane pole, vlastnictvi zasobniku */
    size_t cap;    /**< pocet mist, kam se polozka vejde */
    size_t len;    /**< pocet polozek, ktere v poli stoji */
} stack_t;

/**
 * @brief Jeden symbol prave strany pravidla.
 *
 * U IT_TERM se porovnava i sym, u IT_NONTERM staci kind: vsechna E jsou
 * zamenitelna, takze se pravidla lisi delekou nebo terminalem.
 */
typedef struct
{
    item_kind_t kind; /**< IT_TERM, nebo IT_NONTERM */
    sym_t sym;        /**< terminal, vyznam jen u IT_TERM */
} rsym_t;

/**
 * @brief Jedno pravidlo gramatiky, jak ho match_rule() prochazi symbol po
 *        symbolu.
 *
 * @see docs/pravidla_redukce.md - cislovani pravidel 1 az 13
 */
typedef struct
{
    int number;    /**< cislo pravidla 1 az 13, urcuje, jake AST se postavi */
    size_t len;    /**< pocet platnych polu rhs, 1 az 3 */
    rsym_t rhs[3]; /**< prava strana, nejdelsi pravidlo ma tri symboly */
} rule_t;

#endif //IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_INTERNAL_H
