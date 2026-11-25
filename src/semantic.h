/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_SEMANTIC_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_SEMANTIC_H

#include "ast.h"
#include "symtable.h"

/*
Who owns the symbol table (#40):
  - main.c CREATES the scope stack, once parsing succeeded, right before it
    calls semantic_analyze().
  - Semantic analysis is the only one that FILLS and READS it. The second
    pass pushes and pops scopes as it descends the AST; the parser does not
    include symtable.h and never touches the table.
  - main.c RELEASES it with one scope_stack_free() at the end of the
    translation, after a success and after an error alike. scope_stack_free
    also frees the scopes left open, so on an error the analysis pops
    nothing and frees nothing, it just returns the error code.

The function table is the other way round, semantic analysis creates and
frees it itself: nobody else needs it and it lives for exactly one call of
semantic_analyze(). The signatures collected by the first pass point into
the AST arena, so they are void once ast_release_all() runs.

What the analysis writes into the AST for codegen:
  - Node.type on every expression node, calls and value members included;
    codegen never recomputes a type of its own (#49),
  - an N_CAST node wherever Int widens to Double (Spec 1.3, p.4), so the
    implicit conversions of the language are explicit in the AST afterwards,
  - Node.type of a block (N_BLOCK) is the type of its result by rule 2
    (Spec 2.3, p.6),
  - func_def.ret_type and ext_method.ret_type of a function without an
    annotation, which codegen takes as the final return type,
  - an N_IDENT that turned out to be a call of a function without a
    parameter list (PARAMLISTS) becomes an N_CALL with no argument list.

What the analysis expects from the parser beyond ast.h:
  - for_stmt.guards holds the condition expressions of the guards
    themselves, not wrapper nodes (grammar, rule 90),
  - has_ret_type is false for a function without a return type annotation;
    ret_type is not read in that case,
  - ext_block.receiver is an N_PARAM node with the name and the type of the
    receiver (grammar, rule 91),
  - the literal () is an N_IDENT named "()" (UNIT_LITERAL_NAME, #153).
*/

/* Checks program and fills in the types and the conversions. Returns 0, or
 * an error code from Spec 6, p.18 (3, 4, 5, 6, 7, 10, 99); the first error
 * ends the translation and is described on stderr. */
int semantic_analyze(Node* program, ScopeStack* scopes);

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_SEMANTIC_H
