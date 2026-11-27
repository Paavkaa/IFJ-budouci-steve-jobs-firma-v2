/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpysden00 - Denis Pys
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_CODEGEN_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_CODEGEN_H

#include "ast.h"
#include <stdio.h>

/*
 * AI refactored and tested
 */
#define CODEGEN_OK 0
#define CODEGEN_ERR_INTERNAL 99

/*
Writes the IFJcode26 translation of program to out.
program is an N_PROGRAM that already passed semantic analysis: exactly one
function has is_main set. Nothing but the generated code is written to out.
Returns CODEGEN_OK, or CODEGEN_ERR_INTERNAL when writing or allocation fails,
the AST breaks the contract above or contains a construct the generator does
not support yet; the output is incomplete then and a message goes to stderr.
*/
/*
 * AI refactored and tested
 */
int codegen_generate(const Node* program, FILE* out);

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_CODEGEN_H
