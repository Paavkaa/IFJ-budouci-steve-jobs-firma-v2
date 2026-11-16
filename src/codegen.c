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
    ...
    POPFRAME
    RETURN

Naming: IFJ26 identifiers cannot contain '$' or '%' (Spec 1.1, p.2), so a
function label is "$" + its name and names invented by the generator use '%'.
Neither can collide with a user name.
*/

#include "codegen.h"
#include <stdarg.h>
#include <stdbool.h>

typedef struct
{
    FILE* out;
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

/* Generates one statement of a function body. False on failure. */
static bool gen_stmt(Gen* g, const Node* stmt)
{
    (void)g;
    return unsupported(stmt);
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
        return unsupported(body);
    }
    for (const Node* stmt = body->block.stmts.head; stmt != NULL;
         stmt = stmt->next)
    {
        if (!gen_stmt(g, stmt))
        {
            return false;
        }
    }
    return true;
}

/* Generates one function definition. The caller prepares TF with
 * CREATEFRAME before CALL; the function turns it into its LF and gives it
 * back on return. False on failure. */
static bool gen_function(Gen* g, const Node* func)
{
    emit(g, "LABEL $%s", func->func_def.name);
    emit(g, "PUSHFRAME");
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

    Gen g = {.out = out};

    emit(&g, ".IFJcode26");
    emit(&g, "CREATEFRAME");
    emit(&g, "CALL $%s", main_func->func_def.name);
    emit(&g, "EXIT int@0");

    for (const Node* item = program->program.items.head; item != NULL;
         item = item->next)
    {
        if (item->kind != N_FUNC_DEF)
        {
            unsupported(item);
            return CODEGEN_ERR_INTERNAL;
        }
        if (!gen_function(&g, item))
        {
            return CODEGEN_ERR_INTERNAL;
        }
    }

    if (fflush(out) != 0 || ferror(out))
    {
        return CODEGEN_ERR_INTERNAL;
    }
    return CODEGEN_OK;
}
