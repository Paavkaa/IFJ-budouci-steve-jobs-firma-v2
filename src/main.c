/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

#include <stdio.h>
#include <stdlib.h>

#include "lexer.h"

int main(void)
{
    lexer_init(stdin);

    /* Temporary driver for #27: no parser exists yet, so main drains the lexer
 * to the end just to give a lexical error somewhere to surface. The parser
 * replaces this loop and takes freeing attr.str with it (lexer.h: "lexer
 * allocates / parser frees"). The reporting below stays. */
    token_t token;
    do
    {
        token = lexer_next_token();
        if (token.type == TOKEN_ID || token.type == TOKEN_STRING_LIT)
        {
            free(token.attr.str);
        }
    }
    while (token.type != TOKEN_EOF);

    /* Format is ad-hoc; #36 reports syntax errors the same way, so if the team
 * settles on a shared reporter this moves there. */
    lexer_status_t status = lexer_status();
    if (status.code != 0)
    {
        fprintf(stderr, "%s at line %d, col %d\n",
                status.code == 1 ? "lexical error" : "internal error",
                status.line, status.col);
    }

    lexer_cleanup();
    return status.code;
}
