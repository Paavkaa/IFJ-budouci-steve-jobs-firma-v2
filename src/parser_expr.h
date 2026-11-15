/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: Vojtech Tmej xtmejvo00
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_H
#include "ast.h"

/* TODO: docasne, nez parser.c prevezme sdileny parser_status() (viz #36) */
int parse_expr_status(void);

/* Precedencni analyza jednoho vyrazu. Rozhoduje tabulka v
   docs/precedencni_tabulka.md a pravidla v docs/pravidla_redukce.md.

   Vraci koren AST vyrazu, pri chybe NULL. Kod chyby vrati
   parse_expr_status(): 2 syntaxe, 99 alokace (Spec 6, s. 18).

   TODO (#36): prvni token vyrazu cte zatim parse_expr sam do vlastni
   staticke promenne. Volajici tedy nesmi predem nic nacist a na ukoncujici
   token nedosahne; oboji se spravi az presunem do sdileneho stavu parseru.

   Token, na kterem analyza skoncila, tedy prvni token za vyrazem:
   - pri uspechu zustava precteny jako lookahead a patri volajicimu, ktery
     od nej pokracuje,
   - pri chybe ho uvolni parse_expr, protoze zadny dalsi preklad nenasleduje.

   Retezce, ktere lexer alokoval pro TOKEN_ID a TOKEN_STRING_LIT uvnitr
   vyrazu, uvolni parse_expr. Co z nich ma prezit, drzi AST jako vlastni
   kopii. */
Node *parse_expr(void);

#endif //IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_EXPR_H
