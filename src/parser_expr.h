/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: Vojtech Tmej xtmejvo00, xpytlia00 - Adam Pytlik
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_H
#include "ast.h"
#include "lexer.h"
#include "parser.h"

/**
 * @file
 * @brief Verejny kontrakt precedencni analyzy jednoho vyrazu.
 *
 * Modul prelozi jeden vyraz z vystupu lexeru na AST. Je posunovo-redukcni:
 * zadna rekurze ani predvidani do hloubky, o kazdem kroku rozhoduje jedina
 * bunka precedencni tabulky.
 *
 * O chovani se deleji dve rucni tabulky v docs/:
 * - precedencni_tabulka.md - kdy se posunuje a kdy se redukuje,
 * - pravidla_redukce.md - ktere pravidlo se uplatni a jake AST z nej vznikne.
 */

/**
 * @brief Precedencni analyza jednoho vyrazu.
 *
 * Stav parseru (aktualni token, kod chyby, hloubka zavorek) drzi volajici v
 * parseru; analyza si ho pujcuje pres parser_peek() a parser_consume() a kod
 * chyby zapisuje pres parser_set_error(). Zadny vlastni lexer si nedrzi, takze
 * navazujici rekurzivni sestup vidi presne ten token, na kterem analyza
 * skoncila.
 *
 * @return koren AST vyrazu, pri chybe NULL; kod chyby je v p->code
 *         (2 syntaxe, 99 alokace - Spec 6, s. 18). Token za vyrazem zustava
 *         nezkonzumovany a patri volajicimu.
 *
 * @see docs/precedencni_tabulka.md - rozhoduje, kdy se redukuje
 * @see docs/pravidla_redukce.md - rozhoduje, na co se redukuje
 */
Node* parser_parse_expr(Parser* p, ExprContext ctx);

/**
 * @brief True pro token, kterym muze vyraz zacit.
 *
 * Pouziva ho strukturalni parser, kdyz rozhoduje, zda radek nebo blok
 * pokracuje.
 */
bool parser_can_start_expr(token_type_t t);

/**
 * @name Sdilene pomocne funkce parseru
 * Pomocne funkce pro proud tokenu a AST, implementovane v parser.c. Analyza
 * vyuziva lookahead volajiciho namisto vlastni pozice v lexeru.
 * @{
 */
void parser_set_error(Parser* p, int code);
token_t parser_peek(Parser* p, size_t offset);
token_t parser_consume(Parser* p);
bool parser_expect(Parser* p, token_type_t expected, token_t* out_tok);
char* parser_take_arena_string(Parser* p, token_t* tok);
Node* parser_make_node(Parser* p, NodeKind kind, Pos pos);
/** @} */

/**
 * @brief Strukturalni hook pro if jako vyraz.
 *
 * Vyrazove jadro si ho pujcuje z parser.c, protoze if ma vlastni vetve a
 * odsazeni (implementuje parser.c).
 */
Node* parser_parse_if_expr(Parser* p);

/** @brief Uvolni Parser, ktery jeho vlastnik zahodi (implementuje parser.c). */
void parser_release(Parser* p);

/**
 * @name Jednorazove rozhrani pro testy
 * Rozhrani pro testy vyrazoveho jadra (tests/parser_expr_test.cpp), ktere si
 * Parser nedrzi. parse_expr() precte prave jeden vyraz z aktualni pozice
 * lexeru, kod vraci pres parse_expr_status() a cokoli jineho nez konec
 * logickeho radku nebo konec vstupu je chyba 2.
 * @{
 */
int parse_expr_status(void);
Node* parse_expr(void);

/** @} */

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_H
