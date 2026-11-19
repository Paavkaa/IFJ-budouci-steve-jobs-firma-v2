/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej, xpytlia00 - Adam Pytlik
*/

#include <stdio.h>

#include "ast.h"
#include "lexer.h"
#include "parser.h"

/*
Translator driver: reads the whole program from stdin, parses it and returns
the exit code. Semantic analysis and code generation will hang off the same
AST once their modules exist.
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

    /* The AST lives in the arena; on failure parser_parse released it */
    ast_release_all();
    lexer_cleanup();
    return code;
}
