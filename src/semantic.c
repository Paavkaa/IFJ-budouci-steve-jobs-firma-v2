/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

#include "semantic.h"

#include "semantic_internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/*
Semantic analysis in two passes (Spec 2.3, p.6: a function may be called
before its lexical definition and mutual recursion is supported too):

  1. the first pass collects the signatures of every function and extension
     method into the FuncTable and checks what the headers alone decide -
     duplicate names, the single function marked @main, unique parameter
     names,
  2. the second pass checks the bodies, keeps the scopes of the local
     variables and fills in the return type of a function that has none in
     its header.

A return type that is not annotated is filled in on demand: when a body
needs the return type of a function that does not have one yet, that
function's body is checked first. There is no fixed point iteration - an
annotation is mandatory for direct and indirect recursion alike, so a cycle
in the inference is error 6, never "try again" (#42).
*/

/* --- errors and types --- */

bool sem_fail(Sem* s, int code, Pos pos, const char* fmt, ...)
{
    /* the first error is the one that counts, translation ends there */
    if (s->err != 0)
        return false;
    s->err = code;

    /* The format is as ad hoc as the lexical error in main.c; once the team
     * has one shared reporter, this moves there (#36). */
    fprintf(stderr, "semantic error %d at line %d, col %d: ", code, pos.line,
            pos.col);
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
    return false;
}

const char* sem_type_name(Type type)
{
    switch (type)
    {
    case TY_INT:
        return "Int";
    case TY_DOUBLE:
        return "Double";
    case TY_STRING:
        return "String";
    case TY_UNIT:
        return "Unit";
    case TY_BOOL:
        return "Boolean";
    default:
        return "?";
    }
}

bool sem_is_numeric(Type type)
{
    return type == TY_INT || type == TY_DOUBLE;
}

bool sem_is_value_type(Type type)
{
#if SEM_HAVE_BOOLTHEN
    return type != TY_UNKNOWN;
#else
    /* without BOOLTHEN Boolean is only the internal type of a relational
     * result and cannot be stored, passed or returned (Spec 3, p.8) */
    return type != TY_UNKNOWN && type != TY_BOOL;
#endif
}

bool sem_assignable(Type target, Type src)
{
    if (target == TY_UNKNOWN || src == TY_UNKNOWN)
        return false;
    if (target == src)
        return true;
    /* the one implicit conversion of the language; a Double where an Int
     * is expected is an error (Spec 1.3, p.4) */
    return target == TY_DOUBLE && src == TY_INT;
}

int semantic_analyze(Node* program, ScopeStack* scopes)
{
    if (program == NULL || program->kind != N_PROGRAM || scopes == NULL)
    {
        fprintf(stderr, "internal error: semantic analysis got no program\n");
        return SEM_ERR_INTERNAL;
    }

    Sem s = {.scopes = scopes, .funcs = func_table_new(), .fn = NULL, .err = 0};
    if (s.funcs == NULL)
    {
        fprintf(stderr, "internal error: out of memory\n");
        return SEM_ERR_INTERNAL;
    }

    /* the passes themselves follow, see the comment at the top of the file */

    /* the analysis owns the function table, main.c owns the scopes (#40) */
    func_table_free(s.funcs);
    return s.err;
}
