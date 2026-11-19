/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: Vojtech Tmej xtmejvo00
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_H
#include "ast.h"

/**
 * @file
 * @brief Verejny kontrakt precedencni analyzy jednoho vyrazu.
 *
 * Modul prelozi jeden vyraz z vystupu lexeru na AST. Je posunovo-redukcini:
 * zadna rekurze ani predvidani do hloubky, o kazdem kroku rozhoduje jedina
 * bunka precedencni tabulky.
 *
 * O chovani se deleji dve rucni tabulky v docs/:
 * - precedencni_tabulka.md - kdy se posunuje a kdy se redukuje,
 * - pravidla_redukce.md - ktere pravidlo se uplatni a jake AST z nej vznikne.
 *
 * Stav analyzy, tedy aktualni token i chybovy kod, ma modul zatim vlastni.
 * Chybu proto hlasi vlastnim parse_expr_status(), nikoli sdilenym
 * parser_status(); viz TODO (#36) u parse_expr().
 */

/**
 * @brief Kod chyby naposledy bezici analyzy.
 *
 * TODO: docasne, nez parser.c prevezme sdileny parser_status() (viz #36)
 *
 * Volat az po navratu parse_expr(): pred analyzou je hodnota 0 a kazde
 * volani parse_expr() ji prepise podle sveho vysledku.
 *
 * @return 0 pokud analyza neskoncila chybou, jinak 2 syntaxe nebo 99
 *         alokace (Spec 6, s. 18)
 */
int parse_expr_status(void);

/**
 * @brief Precedencni analyza jednoho vyrazu.
 *
 * Rozhoduje tabulka v docs/precedencni_tabulka.md a pravidla v
 * docs/pravidla_redukce.md.
 *
 * @return koren AST vyrazu, pri chybe NULL. Kod chyby vrati
 *         parse_expr_status(): 2 syntaxe, 99 alokace (Spec 6, s. 18).
 *
 * TODO (#36): prvni token vyrazu cte zatim parse_expr sam do vlastni
 * staticke promenne. Volajici tedy nesmi predem nic nacist a na ukoncujici
 * token nedosahne; oboji se spravi az presunem do sdileneho stavu parseru.
 *
 * Token, na kterem analyza skoncila, tedy prvni token za vyrazem:
 * - pri uspechu zustava precteny jako lookahead a patri volajicimu, ktery
 *   od nej pokracuje,
 * - pri chybe ho uvolni parse_expr, protoze zadny dalsi preklad nenasleduje.
 *
 * Retezce, ktere lexer alokoval pro TOKEN_ID a TOKEN_STRING_LIT uvnitr
 * vyrazu, uvolni parse_expr. Co z nich ma prezit, drzi AST jako vlastni
 * kopii.
 *
 * **beware:** dokud neni #36 vyresene, "patri volajicimu" znamena jen to,
 * ze analyza token neuvolnila - zadny pristup na nej zatim neexistuje,
 * lezi v soukrome staticke promenne parser_expr.c.
 *
 * **beware:** vyraz ukonci i token, ktery tam nepatri. Cokoliv, co neni
 * operatorem vyrazu - klicove slovo, ';', novy radek ci TOKEN_EOF - ma v
 * tabulce tvar konciciho '$', takze analyza vyraz prijme a token necha
 * stat. Chybejici oddelovac mezi vyrazem a dalsi konstrukci proto neni
 * chyba teto analyzy.
 *
 * @see docs/precedencni_tabulka.md - rozhoduje, kdy se redukuje
 * @see docs/pravidla_redukce.md - rozhoduje, na co se redukuje
 */
Node *parse_expr(void);

#endif //IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_H
