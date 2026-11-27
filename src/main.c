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

/**
 * @file
 * @brief Entry point of the IFJ26 translator.
 *
 * One program per run: read it from stdin, translate it, write the IFJcode26
 * target code to stdout and any diagnostics to stderr.
 */

/**
 * @brief Translates the single program on stdin.
 *
 * Translator driver, a filter from stdin to stdout (#66): reads the whole
 * program from stdin, parses it and writes the IFJcode26 translation to
 * stdout. Semantic analysis (#132) runs between the parser and the code
 * generator on the same AST and fills in the types codegen relies on. The
 * driver owns the scope stack of the analysis (see semantic.h): it creates it
 * once parsing succeeded and frees it after a success and an error alike.
 *
 * @return 0 on success, otherwise the exit code of the first failing phase
 *         (Spec 6)
 */
int main(void)
{
    lexer_init(stdin);

    Node* program = NULL;
    int code = parser_parse(&program);

    if (code != 0 && code != 3)
    {
        /* The lexer knows where it stopped; the parser does not report a
         * position of its own yet (#36). An undefined type (3) it reports
         * itself, together with the place of the type (#197) */
        lexer_status_t status = lexer_status();
        fprintf(stderr, "%s error at line %d, col %d\n",
                code == 1   ? "lexical"
                : code == 2 ? "syntax"
                            : "internal",
                status.line, status.col);
    }
    else if (code == 0)
    {
        ScopeStack* scopes = scope_stack_new();
        if (scopes == NULL)
        {
            fprintf(stderr, "internal error: out of memory\n");
            code = 99;
        }
        else
        {
            /* The analysis describes its own errors on stderr */
            code = semantic_analyze(program, scopes);
        }
        if (code == 0)
        {
            code = codegen_generate(program, stdout);
        }
        scope_stack_free(scopes);
    }

    /* The AST lives in the arena; on failure parser_parse released it */
    ast_release_all();
    lexer_cleanup();
    return code;
}
