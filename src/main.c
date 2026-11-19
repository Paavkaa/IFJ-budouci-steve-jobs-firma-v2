/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej, xpytlia00 - Adam Pytlik,
        xpysden00 - Denis Pys
*/

#include <stdio.h>

#include "ast.h"
#include "codegen.h"
#include "lexer.h"
#include "parser.h"
#include "semantic.h"
#include "symtable.h"

/*
Translator driver, a filter from stdin to stdout (#66): reads the whole
program from stdin, parses it, checks it and writes the IFJcode26 translation
to stdout. Diagnostics go to stderr and the exit code is the one of the first
failing phase (Spec 6).

All three phases share one AST: the parser builds it, semantic analysis
annotates it with types and conversions (#132) and the generator only reads
it. The scope stack is created here and freed here, after a success and after
an error alike (#40, semantic.h) - and before the arena, because the names in
it point there (symtable.h).
*/
int main(void)
{
    lexer_init(stdin);

    Node* program = NULL;
    int code = parser_parse(&program);

    if (code != 0)
    {
        /* The lexer knows where it stopped; the parser does not report a
         * position of its own yet (#36) */
        lexer_status_t status = lexer_status();
        fprintf(stderr, "%s error at line %d, col %d\n",
                code == 1   ? "lexical"
                : code == 2 ? "syntax"
                            : "internal",
                status.line, status.col);
    }

    ScopeStack* scopes = NULL;
    if (code == 0)
    {
        /* Semantic analysis describes its own errors and only hands back the
         * code; the function table it needs is its own business */
        scopes = scope_stack_new();
        if (scopes == NULL)
        {
            fprintf(stderr, "internal error: out of memory\n");
            code = 99;
        }
        else
        {
            code = semantic_analyze(program, scopes);
        }
    }

    if (code == 0)
    {
        code = codegen_generate(program, stdout);
    }

    /* Frees the scopes semantic analysis left open on an error as well */
    scope_stack_free(scopes);
    /* The AST lives in the arena; on failure parser_parse released it */
    ast_release_all();
    lexer_cleanup();
    return code;
}
