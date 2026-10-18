#include "lexer.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "lexer_internal.h"

/* The single instance behind the public API. Zero-initialized by the C
 * runtime, which is what lets lexer_state_init decide to allocate. */
static lexer_t l;

void lexer_state_init(lexer_t* lexer, FILE* file)
{
    lexer->error = LEXER_NO_ERROR;
    if (lexer->buf == NULL)
    {
        size_t buf_size = 1024;
        if ((lexer->buf = malloc(buf_size)) == NULL)
        {
            lexer->error = LEXER_ALLOC_ERROR;
            return;
        }
        lexer->cap = buf_size;
    }

    lexer->file = file;
    lexer->len = 0;
    lexer->pos = 0;
    lexer->line = 1;
    lexer->col = 1;
}

void lexer_state_cleanup(lexer_t* lexer)
{
    free(lexer->buf);
    lexer->buf = NULL;
    lexer->cap = 0;
    lexer->len = 0;
    lexer->pos = 0;
    lexer->line = 1;
    lexer->col = 1;
    lexer->error = LEXER_NO_ERROR;
}

void lexer_init(FILE* file)
{
    lexer_state_init(&l, file);
}

void lexer_cleanup(void)
{
    lexer_state_cleanup(&l);
}

int lexer_read_char(lexer_t* lexer)
{
    if (lexer->pos < lexer->len)
    {
        return (unsigned char)lexer->buf[lexer->pos++];
    }
    int c = getc(lexer->file);

    if (c == EOF)
    {
        if (ferror(lexer->file)) lexer->error = LEXER_READ_ERROR;
        return c;
    }

    if (lexer->len == lexer->cap)
    {
        size_t new_cap = lexer->cap * 2;
        char* new_buf = realloc(lexer->buf, new_cap);
        if (new_buf == NULL)
        {
            lexer->error = LEXER_ALLOC_ERROR;
            return (EOF);
        }
        lexer->buf = new_buf;
        lexer->cap = new_cap;
    }
    lexer->buf[lexer->len] = (char)c;

    lexer->pos++;
    lexer->len++;

    return c;
}

void lexer_rewind(lexer_t* lexer, size_t n)
{
    assert(lexer->pos <= lexer->len);
    assert(n <= lexer->pos);
    lexer->pos -= n;
}

int lexer_peek_char(lexer_t* lexer, size_t n)
{
    size_t start = lexer->pos;
    int c = EOF;
    for (size_t i = 0; i < n; i++)
    {
        c = lexer_read_char(lexer);
        if (c == EOF) break;
    }
    lexer_rewind(lexer, lexer->pos - start);
    return c;
}

const char* lexer_lexeme(const lexer_t* lexer, size_t* length)
{
    *length = lexer->pos;
    return lexer->buf;
}

void lexer_commit(lexer_t* lexer)
{
    if (lexer->pos == 0) return;
    for (size_t i = 0; i < lexer->pos; i++)
    {
        if (lexer->buf[i] == '\n')
        {
            lexer->line++;
            lexer->col = 1;
        }
        else
        {
            lexer->col++;
        }
    }
    memmove(lexer->buf, lexer->buf + lexer->pos, lexer->len - lexer->pos);
    lexer->len -= lexer->pos;
    lexer->pos = 0;
}
