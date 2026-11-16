/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpysden00 - Denis Pys
*/

/*
Code generator: walks the AST and writes IFJcode26 (Spec 7, p.18).

Layout of the generated program:
    .IFJcode26
    CREATEFRAME
    CALL $<main>       the @main function, whatever its name
    EXIT int@0         functions below are entered only through CALL
    LABEL $<function>  one block per function definition
    PUSHFRAME
    DEFVAR ...         every local of the function, see below
    ...
    POPFRAME
    RETURN

Naming: IFJ26 identifiers cannot contain '$' or '%' (Spec 1.1, p.2), so a
function label is "$" + its name and names invented by the generator use '%'.
Neither can collide with a user name.

Frames and locals (#53): the caller runs CREATEFRAME and CALL, the callee
turns TF into its own LF with PUSHFRAME and gives it back with POPFRAME
before RETURN. Every activation therefore has its own LF and recursion
cannot mix up locals. All locals of a function are declared right after
PUSHFRAME: a second DEFVAR of the same variable is error 52, so a DEFVAR
must never sit inside a loop. A local is named "<name>$<n>", n counting the
variable definitions of the function in source order, so a shadowing
definition in a nested block (Spec 2.2, p.5) gets its own variable.

A term (literal or variable) is written directly as an instruction operand.
*/

#include "codegen.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* A visible local variable: source name and its number within the function */
typedef struct
{
    const char* name;
    unsigned id;
} Binding;

typedef struct
{
    FILE* out;
    const Node* program;
    /* Visible variables, innermost last; a block truncates it back on exit */
    Binding* bindings;
    size_t binding_count;
    size_t binding_cap;
    /* Variable definitions of the current function seen so far */
    unsigned var_count;
} Gen;

/* Writes one formatted instruction line. Write errors are checked once at the
 * end through ferror. */
static void emit(Gen* g, const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vfprintf(g->out, fmt, args);
    va_end(args);
    fputc('\n', g->out);
}

/* Reports a node the generator cannot translate and returns false so the
 * caller can propagate the failure. */
static bool unsupported(const Node* node)
{
    fprintf(stderr, "codegen: unsupported construct (node kind %d) at %d:%d\n",
            (int)node->kind, node->pos.line, node->pos.col);
    return false;
}

/* Makes name visible as local number id. False if allocation fails. */
static bool bind(Gen* g, const char* name, unsigned id)
{
    if (g->binding_count == g->binding_cap)
    {
        size_t cap = g->binding_cap == 0 ? 16 : g->binding_cap * 2;
        Binding* grown = realloc(g->bindings, cap * sizeof(Binding));
        if (grown == NULL)
        {
            fprintf(stderr, "codegen: out of memory\n");
            return false;
        }
        g->bindings = grown;
        g->binding_cap = cap;
    }
    g->bindings[g->binding_count].name = name;
    g->bindings[g->binding_count].id = id;
    g->binding_count++;
    return true;
}

/* Returns the innermost visible variable called name, NULL (with a message)
 * if there is none - semantic analysis rejects that program (error 3). */
static const Binding* resolve(const Gen* g, const char* name)
{
    for (size_t i = g->binding_count; i > 0; i--)
    {
        if (strcmp(g->bindings[i - 1].name, name) == 0)
        {
            return &g->bindings[i - 1];
        }
    }
    fprintf(stderr, "codegen: undefined variable '%s'\n", name);
    return NULL;
}

/* Writes the operand of a local variable, e.g. "LF@count$2". */
static void put_var(Gen* g, const char* name, unsigned id)
{
    fprintf(g->out, "LF@%s$%u", name, id);
}

/* Writes a string constant. Characters 0-32, '#', '\' and everything
 * outside printable ASCII go out as a three-digit \xyz escape (Spec 7.3,
 * p.20); the value itself is never quoted. */
static void put_string(Gen* g, const char* value)
{
    fputs("string@", g->out);
    for (const unsigned char* c = (const unsigned char*)value; *c != '\0'; c++)
    {
        if (*c <= 32 || *c == '#' || *c == '\\' || *c >= 127)
        {
            fprintf(g->out, "\\%03u", (unsigned)*c);
        }
        else
        {
            fputc(*c, g->out);
        }
    }
}

/* True for a literal or a variable, which can be written as an operand. */
static bool is_term(const Node* expr)
{
    switch (expr->kind)
    {
    case N_INT_LIT:
    case N_DOUBLE_LIT:
    case N_STRING_LIT:
    case N_BOOL_LIT:
    case N_IDENT:
        return true;
    default:
        return false;
    }
}

/* Writes a term as an operand: float in printf's %a form (Spec 7.3, p.20),
 * a variable as its LF name. False if a variable is not visible. */
static bool put_term(Gen* g, const Node* term)
{
    switch (term->kind)
    {
    case N_INT_LIT:
        fprintf(g->out, "int@%" PRId64, term->int_lit.value);
        return true;
    case N_DOUBLE_LIT:
        fprintf(g->out, "float@%a", term->double_lit.value);
        return true;
    case N_STRING_LIT:
        put_string(g, term->string_lit.value);
        return true;
    case N_BOOL_LIT:
        fputs(term->bool_lit.value ? "bool@true" : "bool@false", g->out);
        return true;
    case N_IDENT:
    {
        const Binding* b = resolve(g, term->ident.name);
        if (b == NULL)
        {
            return false;
        }
        put_var(g, b->name, b->id);
        return true;
    }
    default:
        return unsupported(term);
    }
}

/* Returns the user function called name, NULL if there is none (a built-in
 * function or a program semantic analysis would reject). */
static const Node* find_function(const Gen* g, const char* name)
{
    for (const Node* item = g->program->program.items.head; item != NULL;
         item = item->next)
    {
        if (item->kind == N_FUNC_DEF && strcmp(item->func_def.name, name) == 0)
        {
            return item;
        }
    }
    return NULL;
}

/* Generates a call of a user function: a fresh TF, then CALL. False on
 * failure. */
static bool gen_call(Gen* g, const Node* call, const char* name,
                     const List* arg_lists)
{
    const Node* callee = find_function(g, name);
    if (callee == NULL)
    {
        return unsupported(call);
    }
    for (const Node* list = arg_lists->head; list != NULL; list = list->next)
    {
        if (list->arg_list.args.head != NULL)
        {
            return unsupported(call);
        }
    }
    emit(g, "CREATEFRAME");
    emit(g, "CALL $%s", name);
    return true;
}

/* Generates an expression whose value is not used: a term has no side
 * effect and produces no code. False on failure. */
static bool gen_discard(Gen* g, const Node* expr)
{
    if (is_term(expr))
    {
        return true;
    }
    if (expr->kind == N_CALL)
    {
        return gen_call(g, expr, expr->call.name, &expr->call.arg_lists);
    }
    return unsupported(expr);
}

/* Stores the value of expr into local number id of name. False on failure. */
static bool gen_store(Gen* g, const char* name, unsigned id, const Node* expr)
{
    if (!is_term(expr))
    {
        return unsupported(expr);
    }
    fputs("MOVE ", g->out);
    put_var(g, name, id);
    fputc(' ', g->out);
    bool ok = put_term(g, expr);
    fputc('\n', g->out);
    return ok;
}

static bool gen_stmt(Gen* g, const Node* stmt);

/* Generates the statements of a block in a scope of their own. False on
 * failure. */
static bool gen_block(Gen* g, const Node* block)
{
    size_t outer = g->binding_count;
    for (const Node* stmt = block->block.stmts.head; stmt != NULL;
         stmt = stmt->next)
    {
        if (!gen_stmt(g, stmt))
        {
            return false;
        }
    }
    g->binding_count = outer;
    return true;
}

/* Generates one statement of a function body. False on failure. */
static bool gen_stmt(Gen* g, const Node* stmt)
{
    switch (stmt->kind)
    {
    case N_VAR_DEF:
    {
        /* Numbered in the same order as declare_locals; the value is computed
         * before the new name becomes visible. */
        unsigned id = ++g->var_count;
        return gen_store(g, stmt->var_def.name, id, stmt->var_def.init) &&
               bind(g, stmt->var_def.name, id);
    }
    case N_ASSIGN:
    {
        const Binding* b = resolve(g, stmt->assign.name);
        return b != NULL && gen_store(g, b->name, b->id, stmt->assign.value);
    }
    case N_EXPR_STMT:
        return gen_discard(g, stmt->expr_stmt.expr);
    case N_CALL_STMT:
        return gen_call(g, stmt, stmt->call_stmt.name,
                        &stmt->call_stmt.arg_lists);
    case N_BLOCK:
        return gen_block(g, stmt);
    default:
        return unsupported(stmt);
    }
}

/* Emits a DEFVAR for every variable definition in stmt, nested blocks
 * included. Must number definitions in the same order as gen_stmt visits
 * them, so a statement kind that gains a nested block in gen_stmt needs the
 * same recursion here. */
static void declare_locals(Gen* g, const Node* stmt)
{
    switch (stmt->kind)
    {
    case N_BLOCK:
        for (const Node* s = stmt->block.stmts.head; s != NULL; s = s->next)
        {
            declare_locals(g, s);
        }
        break;
    case N_VAR_DEF:
        g->var_count++;
        fputs("DEFVAR ", g->out);
        put_var(g, stmt->var_def.name, g->var_count);
        fputc('\n', g->out);
        break;
    default:
        break;
    }
}

/* Generates a function body: a block (multi-line form) or a single
 * expression (single-line form). False on failure. */
static bool gen_body(Gen* g, const Node* body)
{
    if (body == NULL)
    {
        return true;
    }
    if (body->kind != N_BLOCK)
    {
        return gen_discard(g, body);
    }
    return gen_block(g, body);
}

/* Generates one function definition. The caller prepares TF with
 * CREATEFRAME before CALL; the function turns it into its LF and gives it
 * back on return. False on failure. */
static bool gen_function(Gen* g, const Node* func)
{
    emit(g, "LABEL $%s", func->func_def.name);
    emit(g, "PUSHFRAME");

    g->binding_count = 0;
    g->var_count = 0;
    if (func->func_def.body != NULL)
    {
        declare_locals(g, func->func_def.body);
    }
    g->var_count = 0;

    if (!gen_body(g, func->func_def.body))
    {
        return false;
    }
    emit(g, "POPFRAME");
    emit(g, "RETURN");
    return true;
}

/* Returns the single function marked @main, NULL (with a message) if there is
 * none or more than one - semantic analysis rejects both (Spec 2, p.4). */
static const Node* find_main(const Node* program)
{
    const Node* main_func = NULL;
    for (const Node* item = program->program.items.head; item != NULL;
         item = item->next)
    {
        if (item->kind != N_FUNC_DEF || !item->func_def.is_main)
        {
            continue;
        }
        if (main_func != NULL)
        {
            fprintf(stderr, "codegen: more than one @main function\n");
            return NULL;
        }
        main_func = item;
    }
    if (main_func == NULL)
    {
        fprintf(stderr, "codegen: missing @main function\n");
    }
    return main_func;
}

int codegen_generate(const Node* program, FILE* out)
{
    if (program == NULL || program->kind != N_PROGRAM || out == NULL)
    {
        return CODEGEN_ERR_INTERNAL;
    }
    const Node* main_func = find_main(program);
    if (main_func == NULL)
    {
        return CODEGEN_ERR_INTERNAL;
    }

    Gen g = {.out = out, .program = program};

    emit(&g, ".IFJcode26");
    emit(&g, "CREATEFRAME");
    emit(&g, "CALL $%s", main_func->func_def.name);
    emit(&g, "EXIT int@0");

    for (const Node* item = program->program.items.head; item != NULL;
         item = item->next)
    {
        bool ok = item->kind == N_FUNC_DEF ? gen_function(&g, item)
                                           : unsupported(item);
        if (!ok)
        {
            free(g.bindings);
            return CODEGEN_ERR_INTERNAL;
        }
    }
    free(g.bindings);

    if (fflush(out) != 0 || ferror(out))
    {
        return CODEGEN_ERR_INTERNAL;
    }
    return CODEGEN_OK;
}
