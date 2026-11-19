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

Node* sem_coerce(Sem* s, Node* e, Type want)
{
    if (e->type == want)
        return e;

    Node* cast = ast_new(N_CAST, e->pos.line, e->pos.col);
    if (cast == NULL)
    {
        sem_fail(s, SEM_ERR_INTERNAL, e->pos, "out of memory");
        return NULL;
    }
    cast->cast.from = e->type;
    cast->cast.to = want;
    cast->cast.operand = e;
    cast->type = want;
    e->next = NULL; /* in a list the cast replaces e */
    return cast;
}

Node* sem_convert(Sem* s, Node* e, Type want, int code, const char* what)
{
    Node* value = sem_check_expr(s, e);
    if (value == NULL)
        return NULL;
    if (!sem_assignable(want, value->type))
    {
        sem_fail(s, code, value->pos, "%s is %s, expected %s", what,
                 sem_type_name(value->type), sem_type_name(want));
        return NULL;
    }
    return sem_coerce(s, value, want);
}

/* --- the first pass: signatures (#42) --- */

/* The parameter at index, counted across all the lists of the function;
 * NULL past the last one */
static const Node* param_at(const List* lists, size_t index)
{
    for (const Node* list = lists->head; list != NULL; list = list->next)
    {
        for (const Node* param = list->param_list.params.head; param != NULL;
             param = param->next)
        {
            if (index == 0)
                return param;
            index--;
        }
    }
    return NULL;
}

/*
Parameter names have to be unique across all the lists of one function
(PARAMLISTS, Spec 5.10, p.17). A function has a handful of parameters in
practice, so comparing each with each is cheaper and plainer than a helper
table.
*/
static bool check_param_names(Sem* s, const List* lists)
{
    for (size_t i = 0;; i++)
    {
        const Node* a = param_at(lists, i);
        if (a == NULL)
            return true;
        if (!sem_is_value_type(a->param.type))
            return sem_fail(s, SEM_ERR_TYPE, a->pos,
                            "a parameter cannot have type %s",
                            sem_type_name(a->param.type));
        for (size_t j = i + 1;; j++)
        {
            const Node* b = param_at(lists, j);
            if (b == NULL)
                break;
            if (strcmp(a->param.name, b->param.name) == 0)
                return sem_fail(s, SEM_ERR_REDEFINED, b->pos,
                                "parameter %s is defined twice", b->param.name);
        }
    }
}

/*
The field in which a definition holds its body. The address is returned, not
the body itself: a one line body may be replaced by a conversion, and that
has to show up in the AST codegen reads - the record in the table is only the
way to get there (#49).
*/
static Node** fn_body(SymFunc* fn)
{
    if (fn->def->kind == N_FUNC_DEF)
        return &fn->def->func_def.body;
    return &fn->def->ext_method.body;
}

/* Builds a SymFunc out of the definition and inserts it into the table;
 * recv is the N_PARAM node of the receiver for an extension method, else
 * NULL */
static bool collect_signature(Sem* s, Node* def, const Node* recv)
{
    SymFunc fn = {0};
    if (def->kind == N_FUNC_DEF)
    {
        fn.name = def->func_def.name;
        fn.param_lists = &def->func_def.param_lists;
        fn.has_ret_type = def->func_def.has_ret_type;
        fn.ret_type = TY_UNKNOWN;
        if (fn.has_ret_type)
            fn.ret_type = def->func_def.ret_type;
        fn.is_main = def->func_def.is_main;
        fn.def = def;
    }
    else if (def->kind == N_EXT_METHOD && recv != NULL)
    {
        fn.name = def->ext_method.name;
        fn.param_lists = &def->ext_method.param_lists;
        fn.has_ret_type = def->ext_method.has_ret_type;
        fn.ret_type = TY_UNKNOWN;
        if (fn.has_ret_type)
            fn.ret_type = def->ext_method.ret_type;
        fn.def = def;
        fn.is_method = true;
        fn.receiver = recv->param.type;
        fn.recv = recv;
    }
    else
    {
        return sem_fail(s, SEM_ERR_INTERNAL, def->pos,
                        "node %d is not a definition", (int)def->kind);
    }

    if (*fn_body(&fn) == NULL)
        return sem_fail(s, SEM_ERR_INTERNAL, def->pos, "%s has no body",
                        fn.name);
    if (fn.has_ret_type && !sem_is_value_type(fn.ret_type))
        return sem_fail(s, SEM_ERR_TYPE, def->pos, "%s cannot return %s",
                        fn.name, sem_type_name(fn.ret_type));
    if (!check_param_names(s, fn.param_lists))
        return false;

    switch (func_table_insert(s->funcs, fn))
    {
    case SYMTABLE_OK:
        return true;
    case SYMTABLE_ERR_REDEFINED:
        /* overloading is not supported (Spec 2.3, p.6); for methods the
         * name is unique only within one receiver type (Spec 5.9, p.16),
         * which the table itself already tells apart */
        return sem_fail(s, SEM_ERR_REDEFINED, def->pos, "%s is already defined",
                        fn.name);
    default:
        return sem_fail(s, SEM_ERR_INTERNAL, def->pos, "out of memory");
    }
}

/*
The function marked @main (#46): exactly one, with no parameter and with Unit
as its result type (Spec 2, p.4). The form without parentheses (PARAMLISTS)
is allowed - it does satisfy "must have no parameter"; the specification does
not cover that combination. Their number is reported from here only, so that
it is not checked in two places.
*/
static bool collect_main(Sem* s, Node* def, size_t* count)
{
    if (!def->func_def.is_main)
        return true;

    (*count)++;
    if (*count > 1)
        return sem_fail(s, SEM_ERR_REDEFINED, def->pos,
                        "more than one function is marked @main");
    if (param_at(&def->func_def.param_lists, 0) != NULL)
        return sem_fail(s, SEM_ERR_ARGS, def->pos,
                        "a function marked @main must have no parameter");
    if (def->func_def.has_ret_type && def->func_def.ret_type != TY_UNIT)
        return sem_fail(s, SEM_ERR_TYPE, def->pos,
                        "a function marked @main must return Unit");
    return true;
}

static bool collect_signatures(Sem* s, Node* program)
{
    size_t mains = 0;
    for (Node* item = program->program.items.head; item != NULL;
         item = item->next)
    {
        if (item->kind == N_FUNC_DEF)
        {
            if (!collect_main(s, item, &mains) ||
                !collect_signature(s, item, NULL))
                return false;
            continue;
        }
        if (item->kind != N_EXT_BLOCK)
            return sem_fail(s, SEM_ERR_INTERNAL, item->pos,
                            "node %d is not a top level definition",
                            (int)item->kind);

        /* the receiver takes the form of a single explicitly typed
         * parameter (Spec 5.9, p.16) */
        const Node* recv = item->ext_block.receiver;
        if (recv == NULL || recv->kind != N_PARAM)
            return sem_fail(s, SEM_ERR_INTERNAL, item->pos,
                            "extension has no typed receiver");
        if (!sem_is_value_type(recv->param.type))
            return sem_fail(s, SEM_ERR_TYPE, recv->pos, "%s cannot be extended",
                            sem_type_name(recv->param.type));
        for (Node* method = item->ext_block.methods.head; method != NULL;
             method = method->next)
        {
            if (!collect_signature(s, method, recv))
                return false;
        }
    }

    if (mains == 0)
        return sem_fail(s, SEM_ERR_UNDEFINED, program->pos,
                        "no function is marked @main");
    return true;
}

Type sem_ret_type(Sem* s, SymFunc* fn, Pos pos)
{
    if (fn->ret_type != TY_UNKNOWN)
        return fn->ret_type;
    /* The return types of the called functions are filled in before the
     * body is checked (resolve_callees), so an unknown type here means a
     * call cycle with no annotation - it never means "try again" (#42). */
    sem_fail(s, SEM_ERR_TYPE, pos,
             "%s needs a return type annotation, it is part of a call cycle",
             fn->name);
    return TY_UNKNOWN;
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

    collect_signatures(&s, program);

    /* the analysis owns the function table, main.c owns the scopes (#40) */
    func_table_free(s.funcs);
    return s.err;
}
