/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpytlia00 - Adam Pytlik
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_H

#include "ast.h"

/*
Parses one complete program from the already initialized lexer
  Returns 0 on success, otherwise 1 (lexical), 2 (syntax), or 99 (internal)
  On success, *out owns the AST, on failure, *out is NULL
  On failure the shared AST arena is released as well, so any AST obtained
  from an earlier call is invalidated too
  The Unit literal has no node kind of its own, so it is represented as
  an N_IDENT named UNIT_LITERAL_NAME (parser_expr.h)
*/
int parser_parse(Node** out);

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_PARSER_H
