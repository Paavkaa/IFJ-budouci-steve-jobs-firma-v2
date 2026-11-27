/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej, xpavelt00 - Tereza Pavelkova
*/

#include "lexer.h"

#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "lexer_internal.h"

/**
 * @file
 * @brief Lexer implementation: the scanner behind lexer.h and the helpers
 *        declared in lexer_internal.h.
 *
 * One private instance serves the whole translator. lexer_next_token() is
 * the driver - it runs the INDENT/DEDENT machine and the logical-line
 * bookkeeping - while the lexer_scan_* helpers each recognise a single
 * lexeme, always starting at buf[0] with pos == 0 and committing once the
 * lexeme is final.
 *
 * @see lexer.h and lexer_internal.h for the contracts the helpers keep
 */

/**
 * @brief The single instance behind the public API.
 *
 * Zero-initialized by the C runtime, which is what lets lexer_state_init
 * decide to allocate.
 */
static lexer_t l;

// utils
/**
 * @brief Character that may start an identifier.
 *
 * @param c character from the stream
 * @return true for [a-zA-Z_]
 */
static bool is_id_start(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

/**
 * @brief Character allowed inside an identifier.
 *
 * @param c character from the stream
 * @return true for [a-zA-Z0-9_]
 */
static bool is_id_part(int c)
{
    return is_id_start(c) || (c >= '0' && c <= '9');
}

/**
 * @brief Decimal digit.
 *
 * @param c character from the stream
 * @return true for [0-9]
 */
static bool is_digit(int c)
{
    return c >= '0' && c <= '9';
}

int lexer_escape_value(int c)
{
    switch (c)
    {
    case '\\':
        return '\\';
    case '"':
        return '"';
    case 'n':
        return '\n';
    case 'r':
        return '\r';
    case 't':
        return '\t';
    default:
        return EOF;
    }
}

/**
 * @brief Copy a string body, resolving escapes for the single-quoted form.
 *
 * @param body      characters between the delimiters, escapes still there
 * @param length    their length
 * @param multiline true for the triple-quoted form, kept verbatim
 * @return malloc'd NUL-terminated result; decoding only ever shrinks, so
 *         length + 1 bytes suffice. NULL if allocation fails
 *
 * Reached only after the scanner accepted every escape, so
 * lexer_escape_value() cannot return EOF here (asserted).
 */
char* decode(const char* body, size_t length, bool multiline)
{
    char* out = malloc(length + 1); /* decoding only ever shrinks */
    if (out == NULL)
        return NULL;

    size_t n = 0;
    for (size_t i = 0; i < length; i++)
    {
        if (!multiline && body[i] == '\\')
        {
            assert(lexer_escape_value(body[i + 1]) != EOF);
            out[n++] = (char)lexer_escape_value(body[++i]);
        }
        else
        {
            out[n++] = body[i];
        }
    }
    out[n] = '\0';
    return out;
}

// ----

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

    lexer->paren_depth = 0;
    lexer->logical_line_indent = 0; /* a count of spaces, not a column */
    lexer->line_has_token = false;

    lexer->line_indent = 0;
    lexer->indent_stack[0] = 0;
    lexer->indent_depth = 1;
    lexer->pending_dedent = 0;
    lexer->line_start = true;

    lexer->interp_depth = 0;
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

    lexer->paren_depth = 0;
    lexer->logical_line_indent = 0;
    lexer->line_has_token = false;
    lexer->line_indent = 0;
    lexer->indent_stack[0] = 0;
    lexer->indent_depth = 1;
    lexer->pending_dedent = 0;
    lexer->line_start = true;
    lexer->interp_depth = 0;
}

void lexer_init(FILE* file)
{
    lexer_state_init(&l, file);
}

void lexer_cleanup(void)
{
    lexer_state_cleanup(&l);
}

/**
 * @brief Consumes blanks and commits them, so pos == 0 holds for every
 *        scanner.
 *
 * Blanks here are spaces, tabs and CRs (CR tolerated ahead of a LF). The
 * leading spaces of a line that has not started yet are counted into
 * line_indent, the indentation the INDENT/DEDENT machine compares. A tab
 * among those leading blanks, on a line that carries content, is a
 * lexical error.
 */
static void skip_blanks(lexer_t* lexer)
{
    bool measure = lexer->line_start && lexer->col == 1;
    bool leading = true;
    int spaces = 0;
    bool saw_tab = false;
    int c;
    while ((c = lexer_peek_char(lexer, 1)) == ' ' || c == '\t' || c == '\r')
    {
        if (c == ' ' && leading)
        {
            spaces++;
        }
        else
        {
            leading = false;
        }
        if (c == '\t')
        {
            saw_tab = true;
        }
        lexer_read_char(lexer);
    }

    lexer_commit(lexer);

    if (measure)
    {
        lexer->line_indent = spaces;
    }

    if (saw_tab && lexer->line_start && c != '\n' && c != EOF)
    {
        lexer->error = LEXER_LEX_ERROR;
    }
}

token_t lexer_next_token(void)
{
    token_t token = {.type = TOKEN_EOF};

    if (l.error != LEXER_NO_ERROR)
    {
        return token;
    }

    lexer_skip_t skipped;
    if (l.pending_dedent > 0)
    {
        l.pending_dedent--;
        token.type = TOKEN_DEDENT;
        token.line = l.line;
        token.col = l.col;
        return token;
    }

    /* The text of an interpolated string is not made of tokens: blanks,
     * comments, line ends and indentation mean nothing there (#146) */
    if (l.interp_depth > 0 && !l.interp[l.interp_depth - 1].in_expr)
    {
        lexer_scan_interp_text(&l, &token);
        if (l.error == LEXER_NO_ERROR)
        {
            lexer_note_token(&l, &token);
        }
        return token;
    }

    do
    {
        skip_blanks(&l);
        if (l.error != LEXER_NO_ERROR)
        {
            return token;
        }
        int line = l.line;
        int col = l.col;

        if (lexer_peek_char(&l, 1) == '\n')
        {
            skipped = lexer_skip_line_end(&l);
        }
        else
        {
            skipped = lexer_skip_comment(&l);

            /* Both comment forms leave the LF in the stream on purpose, so the
             * next turn of this loop hands it to lexer_skip_line_end - the one
             * place that knows about paren_depth and token-less lines. */
            /*
             * AI refactor:
             *   prompt: "Make both comment forms leave the LF in the stream,
             *   so that lexer_skip_line_end is the only function that decides
             *   about paren_depth and lines without a token."
             */
            if (skipped == LEXER_SKIP_LINE_END)
            {
                skipped = LEXER_SKIP_SPACE;
            }
        }
        if (skipped == LEXER_SKIP_ERROR)
        {
            return token;
        }
        if (skipped == LEXER_SKIP_LINE_END)
        {
            token.type = TOKEN_NEWLINE;
            token.line = line;
            token.col = col;
            l.line_start = true;
            return token;
        }
    } while (skipped != LEXER_SKIP_NONE);

    token.line = l.line;
    token.col = l.col;

    int c = lexer_peek_char(&l, 1);
    if (c == EOF)
    {
        if (l.interp_depth > 0)
        {
            /* the input ended inside ${...} of an interpolated string */
            l.error = LEXER_LEX_ERROR;
            return token;
        }

        if (l.paren_depth == 0 && l.line_has_token)
        {
            l.line_has_token = false;
            l.line_start = true;
            token.type = TOKEN_NEWLINE;
            return token;
        }

        if (l.indent_depth > 1)
        {
            l.pending_dedent = (int)(l.indent_depth - 2);
            l.indent_depth = 1;
            token.type = TOKEN_DEDENT;
        }
        return token;
    }

    /*
     * AI review:
     *   prompt: "Trace the indent stack for nested blocks closed by one
     *   dedent, a dedent to a level never pushed, and EOF inside three
     *   blocks. Compare the emitted INDENT/DEDENT/NEWLINE sequence with the
     *   IFJ26 specification."
     */
    if (l.line_start && l.paren_depth == 0)
    {
        int indent = l.line_indent;
        const size_t max_depth =
            sizeof l.indent_stack / sizeof l.indent_stack[0];
        if (indent > l.indent_stack[l.indent_depth - 1] &&
            l.indent_depth < max_depth)
        {
            l.indent_stack[l.indent_depth++] = indent;
            token.type = TOKEN_INDENT;
            l.line_start = false;
            return token;
        }

        if (indent < l.indent_stack[l.indent_depth - 1])
        {
            while (indent < l.indent_stack[l.indent_depth - 1])
            {
                l.indent_depth--;
                l.pending_dedent++;
            }

            if (indent != l.indent_stack[l.indent_depth - 1])
            {
                l.error = LEXER_LEX_ERROR;
                return token;
            }

            l.pending_dedent--;
            token.type = TOKEN_DEDENT;
            l.line_start = false;
            return token;
        }

        l.line_start = false;
    }

    if (l.interp_depth > 0)
    {
        /* inside ${...}: the innermost frame is in_expr, the text was
         * handled above */
        lexer_interp_t* top = &l.interp[l.interp_depth - 1];
        if (c == '}')
        {
            /* "${}" and a '(' left open inside are malformed */
            if (!top->expr_tokens || l.paren_depth != top->paren_depth)
            {
                l.error = LEXER_LEX_ERROR;
                return token;
            }
            lexer_read_char(&l);
            lexer_commit(&l);
            top->in_expr = false;
            l.paren_depth--;
            token.type = TOKEN_INTERP_EXPR_END;
            token.attr.str = NULL;
            lexer_note_token(&l, &token);
            return token;
        }
        top->expr_tokens = true;
    }

    if (c == 's' && lexer_peek_char(&l, 2) == '"')
    {
        lexer_scan_interp_begin(&l, &token);
    }
    else if (is_id_start(c))
    {
        lexer_scan_identifier(&l, &token);
    }
    else if (is_digit(c) || (c == '.' && is_digit(lexer_peek_char(&l, 2))))
    {
        lexer_scan_number(&l, &token);
    }
    else if (c == '"')
    {
        lexer_scan_string(&l, &token);
    }
    else
    {
        lexer_scan_operator(&l, &token);
    }

    if (l.error == LEXER_NO_ERROR)
    {
        lexer_note_token(&l, &token);
    }
    return token;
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
        if (ferror(lexer->file))
            lexer->error = LEXER_READ_ERROR;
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
        if (c == EOF)
            break;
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
    if (lexer->pos == 0)
        return;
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

bool lexer_keyword_lookup(const char* word, size_t length, token_type_t* type)
{
    for (size_t i = 0; i < sizeof keywords / sizeof keywords[0]; i++)
    {
        if (strlen(keywords[i].word) == length &&
            memcmp(keywords[i].word, word, length) == 0)
        {
            *type = keywords[i].type;
            return true;
        }
    }
    return false;
}

void lexer_scan_identifier(lexer_t* lexer, token_t* token)
{
    assert(lexer->pos == 0);
    assert(lexer->error == LEXER_NO_ERROR);

    token->line = lexer->line;
    token->col = lexer->col;

    int c = lexer_read_char(lexer);
    assert(is_id_start(c));
    while (is_id_part(c = lexer_read_char(lexer)))
    {
    }

    if (c != EOF)
    {
        lexer_rewind(lexer, 1);
    }
    else if (lexer->error != LEXER_NO_ERROR)
    {
        return;
    }

    size_t len;
    const char* word = lexer_lexeme(lexer, &len);

    if (len == 1 && word[0] == '_')
    {
        /* a lexeme of its own, using it is a syntax error (#187) */
        token->type = TOKEN_UNDERSCORE;
        token->attr.str = NULL;

        lexer_commit(lexer);
        return;
    }

    token_type_t keyword;

    if (lexer_keyword_lookup(word, len, &keyword))
    {
        token->type = keyword;
        token->attr.str = NULL;

        lexer_commit(lexer);
        return;
    }

    char* copy = malloc(len + 1);
    if (copy == NULL)
    {
        lexer->error = LEXER_ALLOC_ERROR;
        return;
    }

    memcpy(copy, word, len);
    copy[len] = '\0';

    token->type = TOKEN_ID;
    token->attr.str = copy;
    lexer_commit(lexer);
}

bool lexer_scan_digits(lexer_t* lexer, int* last)
{
    bool digit_seen = false;
    bool after_underscore = false;
    int c;

    for (;;)
    {
        c = lexer_read_char(lexer);
        if (is_digit(c))
        {
            digit_seen = true;
            after_underscore = false;
        }
        else if (c == '_' && digit_seen)
        {
            after_underscore = true;
        }
        else
        {
            break;
        }
    }

    *last = c;
    return digit_seen && !after_underscore;
}

/*
 * AI review:
 *   prompt: "List edge-case number literals (underscores, leading zeros,
 *   exponent without digits, `1.e5`, `3.toString`, overflow) and say for
 *   each whether lexer_scan_number accepts it and whether the specification
 *   does."
 */
void lexer_scan_number(lexer_t* lexer, token_t* token)
{
    assert(lexer->pos == 0);
    assert(lexer->error == LEXER_NO_ERROR);

    token->line = lexer->line;
    token->col = lexer->col;

    bool is_double = false;
    bool dot_of_member = false;
    int c;

    if (is_digit(lexer_peek_char(lexer, 1)))
    {
        if (!lexer_scan_digits(lexer, &c))
        {
            lexer->error = LEXER_LEX_ERROR;
            return;
        }
        /* The fraction is mandatory (Spec 1.1, p.2), so a dot with a letter
         * after it is not part of the literal: in 3.toString it belongs to
         * the member and the literal is the Int 3 (#194) */
        int next = lexer_peek_char(lexer, 1);
        dot_of_member = c == '.' && is_id_start(next) && next != '_';
    }
    else
    {
        c = lexer_read_char(lexer);
        assert(c == '.');
    }

    if (c == '.' && !dot_of_member)
    {
        is_double = true;
        if (!lexer_scan_digits(lexer, &c))
        {
            lexer->error = LEXER_LEX_ERROR;
            return;
        }
    }

    if (c == 'e' || c == 'E')
    {
        is_double = true;
        int sign = lexer_peek_char(lexer, 1);
        if (sign == '+' || sign == '-')
        {
            lexer_read_char(lexer);
        }
        if (!lexer_scan_digits(lexer, &c))
        {
            lexer->error = LEXER_LEX_ERROR;
            return;
        }
    }

    if ((c == 'd' || c == 'D') && is_double)
    {
        c = lexer_read_char(lexer);
    }

    if (c != EOF)
    {
        lexer_rewind(lexer, 1);
    }

    if (is_id_start(lexer_peek_char(lexer, 1)))
    {
        lexer->error = LEXER_LEX_ERROR;
        return;
    }

    size_t len;
    const char* word = lexer_lexeme(lexer, &len);

    if (!is_double && len > 1 && word[0] == '0')
    {
        lexer->error = LEXER_LEX_ERROR;
        return;
    }

    if (len > 0 && (word[len - 1] == 'd' || word[len - 1] == 'D'))
    {
        len--;
    }

    char* digits = malloc(len + 1);
    if (digits == NULL)
    {
        lexer->error = LEXER_LEX_ERROR;
        return;
    }

    size_t n = 0;
    for (size_t i = 0; i < len; i++)
    {
        if (word[i] != '_')
        {
            digits[n++] = word[i];
        }
    }
    digits[n] = '\0';

    char* end = NULL;
    errno = 0;

    if (is_double)
    {
        token->type = TOKEN_DOUBLE_LIT;
        token->attr.dbl_val = strtod(digits, &end);
    }
    else
    {
        token->type = TOKEN_INT_LIT;
        token->attr.int_val = strtoll(digits, &end, 10);
    }

    assert(end != NULL && *end == '\0');
    free(digits);

    if (errno == ERANGE && (!is_double || isinf(token->attr.dbl_val)))
    {
        lexer->error = LEXER_LEX_ERROR;
        return;
    }

    lexer_commit(lexer);
}

/**
 * @brief Read a single-quoted body up to the closing quote.
 *
 * @param lexer state positioned inside the quotes
 * @return true at the closing quote; false on a newline, at EOF, or on an
 *         escape lexer_escape_value() does not know
 */
static bool scan_single_quoted(lexer_t* lexer)
{
    for (;;)
    {
        int c = lexer_read_char(lexer);
        if (c == '"')
            return true;
        if (c == EOF)
            return false;
        if (c == '\n')
            return false;
        if (c == '\\' && lexer_escape_value(lexer_read_char(lexer)) == EOF)
        {
            return false;
        }
    }
}

/**
 * @brief Read a triple-quoted body up to three consecutive quotes.
 *
 * Newlines and backslashes are ordinary content here; only EOF without a
 * closing delimiter fails.
 *
 * @param lexer state positioned inside the quotes
 * @return true after consuming the closing delimiter, false at EOF
 */
static bool scan_triple_quoted(lexer_t* lexer)
{
    for (;;)
    {
        int c = lexer_read_char(lexer);
        if (c == EOF)
            return false;
        if (c == '"' && lexer_peek_char(lexer, 1) == '"' &&
            lexer_peek_char(lexer, 2) == '"')
        {
            lexer_read_char(lexer);
            lexer_read_char(lexer);
            return true;
        }
    }
}

void lexer_scan_string(lexer_t* lexer, token_t* token)
{
    assert(lexer->pos == 0);
    assert(lexer->error == LEXER_NO_ERROR);
    assert(lexer_peek_char(lexer, 1) == '"');

    token->line = lexer->line;
    token->col = lexer->col;

    bool multiline =
        lexer_peek_char(lexer, 2) == '"' && lexer_peek_char(lexer, 3) == '"';

    size_t delimiter_length = multiline ? 3 : 1;

    for (size_t i = 0; i < delimiter_length; i++)
    {
        lexer_read_char(lexer);
    }

    if (!(multiline ? scan_triple_quoted(lexer) : scan_single_quoted(lexer)))
    {
        lexer->error = LEXER_LEX_ERROR;
        return;
    }

    size_t len;
    const char* word = lexer_lexeme(lexer, &len);

    char* value =
        decode(word + delimiter_length, len - 2 * delimiter_length, multiline);
    if (value == NULL)
    {
        lexer->error = LEXER_ALLOC_ERROR;
        return;
    }

    token->type = TOKEN_STRING_LIT;
    token->attr.str = value;
    lexer_commit(lexer);
}

/**
 * @brief decode() for the text of an interpolated string, where "$$" is one
 *        '$'.
 *
 * The scanner let a '$' through only as a pair.
 */
static char* decode_interp(const char* body, size_t length, bool multiline)
{
    char* out = malloc(length + 1); /* decoding only ever shrinks */
    if (out == NULL)
        return NULL;

    size_t n = 0;
    for (size_t i = 0; i < length; i++)
    {
        if (!multiline && body[i] == '\\')
        {
            assert(lexer_escape_value(body[i + 1]) != EOF);
            out[n++] = (char)lexer_escape_value(body[++i]);
        }
        else if (body[i] == '$')
        {
            assert(body[i + 1] == '$');
            out[n++] = body[i++];
        }
        else
        {
            out[n++] = body[i];
        }
    }
    out[n] = '\0';
    return out;
}

/**
 * @brief Reads the text up to the closing quotes or a '$' that is not "$$",
 *        which stay unread.
 *
 * @return false for text that cannot be in the string: the end of the input,
 *         a LF or a bad escape in s"..." (error 1)
 */
static bool scan_interp_chunk(lexer_t* lexer, bool multiline)
{
    for (;;)
    {
        int c = lexer_peek_char(lexer, 1);
        if (c == EOF)
            return false;
        if (c == '"' && (!multiline || (lexer_peek_char(lexer, 2) == '"' &&
                                        lexer_peek_char(lexer, 3) == '"')))
        {
            return true;
        }
        if (c == '$')
        {
            if (lexer_peek_char(lexer, 2) != '$')
                return true;
            lexer_read_char(lexer);
            lexer_read_char(lexer);
            continue;
        }
        if (!multiline && c == '\n')
            return false;

        lexer_read_char(lexer);
        if (!multiline && c == '\\' &&
            lexer_escape_value(lexer_read_char(lexer)) == EOF)
        {
            return false;
        }
    }
}

void lexer_scan_interp_begin(lexer_t* lexer, token_t* token)
{
    assert(lexer->pos == 0);
    assert(lexer->error == LEXER_NO_ERROR);
    assert(lexer_peek_char(lexer, 1) == 's' &&
           lexer_peek_char(lexer, 2) == '"');

    token->line = lexer->line;
    token->col = lexer->col;

    if (lexer->interp_depth == LEXER_INTERP_MAX)
    {
        lexer->error = LEXER_ALLOC_ERROR;
        return;
    }

    /* the same rule as lexer_scan_string: three quotes open a multiline
     * string, so s"""" is s""" followed by text */
    bool multiline =
        lexer_peek_char(lexer, 3) == '"' && lexer_peek_char(lexer, 4) == '"';
    size_t length = multiline ? 4 : 2;
    for (size_t i = 0; i < length; i++)
    {
        lexer_read_char(lexer);
    }

    lexer->interp[lexer->interp_depth++] =
        (lexer_interp_t){.multiline = multiline};
    token->type = TOKEN_INTERP_BEGIN;
    token->attr.str = NULL;
    lexer_commit(lexer);
}

void lexer_scan_interp_text(lexer_t* lexer, token_t* token)
{
    assert(lexer->pos == 0);
    assert(lexer->error == LEXER_NO_ERROR);
    assert(lexer->interp_depth > 0);

    lexer_interp_t* top = &lexer->interp[lexer->interp_depth - 1];
    token->line = lexer->line;
    token->col = lexer->col;
    token->attr.str = NULL;

    if (!scan_interp_chunk(lexer, top->multiline))
    {
        if (lexer->error == LEXER_NO_ERROR)
            lexer->error = LEXER_LEX_ERROR;
        return;
    }

    if (lexer->pos > 0)
    {
        size_t len;
        const char* text = lexer_lexeme(lexer, &len);
        char* value = decode_interp(text, len, top->multiline);
        if (value == NULL)
        {
            lexer->error = LEXER_ALLOC_ERROR;
            return;
        }
        token->type = TOKEN_STRING_LIT;
        token->attr.str = value;
        lexer_commit(lexer);
        return;
    }

    if (lexer_peek_char(lexer, 1) == '"')
    {
        size_t length = top->multiline ? 3 : 1;
        for (size_t i = 0; i < length; i++)
        {
            lexer_read_char(lexer);
        }
        lexer_commit(lexer);
        lexer->interp_depth--;
        token->type = TOKEN_INTERP_END;
        return;
    }

    /* a '$' that is not "$$": ${ or $id, anything else is malformed */
    int next = lexer_peek_char(lexer, 2);
    if (next == '{')
    {
        lexer_read_char(lexer);
        lexer_read_char(lexer);
        lexer_commit(lexer);
        lexer->paren_depth++;
        top->in_expr = true;
        top->expr_tokens = false;
        top->paren_depth = lexer->paren_depth;
        token->type = TOKEN_INTERP_EXPR_BEGIN;
        return;
    }
    if (!is_id_start(next))
    {
        lexer->error = LEXER_LEX_ERROR;
        return;
    }

    lexer_read_char(lexer);
    lexer_commit(lexer); /* the '$', the token starts at the name */
    lexer_scan_identifier(lexer, token);
    if (lexer->error == LEXER_NO_ERROR && token->type != TOKEN_ID)
    {
        /* $if or $true: a keyword or a literal is not a variable */
        lexer->error = LEXER_LEX_ERROR;
    }
}
/**
 * @brief Match the exact annotation "\@main" and commit it.
 *
 * @param lexer state positioned at the '@'
 * @param token receives TOKEN_AT_MAIN with attr.str NULL
 * @return true on the annotation; false sets lexer->error - the lexeme
 *         must spell it out completely and not be glued to an identifier
 */
static bool scan_at_main(lexer_t* lexer, token_t* token)
{
    static const char annotation[] = "@main";

    for (size_t i = 0; i < sizeof annotation - 1; i++)
    {
        if (lexer_read_char(lexer) != annotation[i])
        {
            lexer->error = LEXER_LEX_ERROR;
            return false;
        }
    }
    if (is_id_part(lexer_peek_char(lexer, 1)))
    {
        lexer->error = LEXER_LEX_ERROR;
        return false;
    }

    token->type = TOKEN_AT_MAIN;
    token->attr.str = NULL;
    lexer_commit(lexer);
    return true;
}

bool lexer_scan_operator(lexer_t* lexer, token_t* token)
{
    assert(lexer->pos == 0);
    assert(lexer->error == LEXER_NO_ERROR);

    token->line = lexer->line;
    token->col = lexer->col;

    int c1 = lexer_peek_char(lexer, 1);
    if (c1 == '@')
    {
        return scan_at_main(lexer, token);
    }

    int c2 = lexer_peek_char(lexer, 2);

    for (size_t i = 0; i < sizeof operators / sizeof operators[0]; i++)
    {
        const char* lexeme = operators[i].lexeme;
        size_t length = (lexeme[1] == '\0') ? 1 : 2;

        if (c1 != lexeme[0])
        {
            continue;
        }
        if (length == 2 && c2 != lexeme[1])
        {
            continue;
        }

        for (size_t k = 0; k < length; k++)
        {
            lexer_read_char(lexer);
        }

        token->type = operators[i].type;
        token->attr.str = NULL;
        lexer_commit(lexer);
        return true;
    }

    lexer->error = LEXER_LEX_ERROR;
    return false;
}

lexer_skip_t lexer_skip_comment(lexer_t* lexer)
{
    assert(lexer->pos == 0);
    assert(lexer->error == LEXER_NO_ERROR);

    // INLINE COMMENT
    if (lexer_peek_char(lexer, 1) == '/' && lexer_peek_char(lexer, 2) == '/')
    {
        while (lexer_peek_char(lexer, 1) != '\n' &&
               lexer_peek_char(lexer, 1) != EOF)
        {
            lexer_read_char(lexer);
        }
        lexer_commit(lexer);
        return LEXER_SKIP_LINE_END;
    }

    // BLOCK COMMENT
    if (lexer_peek_char(lexer, 1) == '/' && lexer_peek_char(lexer, 2) == '*')
    {
        lexer_read_char(lexer);
        lexer_read_char(lexer);

        size_t depth = 1;
        bool saw_lf = false;

        while (depth > 0)
        {
            int c = lexer_read_char(lexer);

            if (c == EOF)
            {
                lexer->error = LEXER_LEX_ERROR;
                return LEXER_SKIP_ERROR;
            }

            if (c == '\n')
            {
                saw_lf = true;
            }
            else if (c == '/' && lexer_peek_char(lexer, 1) == '*')
            {
                lexer_read_char(lexer);
                depth++;
            }
            else if (c == '*' && lexer_peek_char(lexer, 1) == '/')
            {
                lexer_read_char(lexer);
                depth--;
            }
        }

        lexer_commit(lexer);

        if (!saw_lf)
        {
            return LEXER_SKIP_SPACE;
        }

        int next;
        while ((next = lexer_peek_char(lexer, 1)) == ' ' || next == '\t')
        {
            lexer_read_char(lexer);
        }
        lexer_commit(lexer);

        if (next != '\n' && next != EOF)
        {
            lexer->error = LEXER_LEX_ERROR;
            return LEXER_SKIP_ERROR;
        }

        return LEXER_SKIP_LINE_END;
    }

    return LEXER_SKIP_NONE;
}

void lexer_note_token(lexer_t* lexer, const token_t* token)
{
    if (!lexer->line_has_token)
    {
        if (lexer->paren_depth == 0)
        {
            lexer->logical_line_indent = lexer->line_indent;
        }
        lexer->line_has_token = true;
    }

    if (token->type == TOKEN_LPAR)
    {
        lexer->paren_depth++;
    }
    else if (token->type == TOKEN_RPAR && lexer->paren_depth > 0)
    {
        /* the level a '${' opened is closed by its '}' only (#146); a ')'
         * without its '(' is still a valid lexeme, the depth stays at zero and
         * the parser reports the syntax error 2 (#195) */
        if (lexer->interp_depth > 0 &&
            lexer->paren_depth ==
                lexer->interp[lexer->interp_depth - 1].paren_depth)
        {
            lexer->error = LEXER_LEX_ERROR;
        }
        else
        {
            lexer->paren_depth--;
        }
    }

    lexer->line_has_token = true;
}

lexer_skip_t lexer_skip_line_end(lexer_t* lexer)
{
    lexer_read_char(lexer);
    lexer_commit(lexer);
    if (lexer->paren_depth > 0)
    {
        int indent = 0;
        while (lexer_peek_char(lexer, 1) == ' ')
        {
            lexer_read_char(lexer);
            indent++;
        }
        lexer_commit(lexer);

        int next = lexer_peek_char(lexer, 1);
        if (next == '\n' || next == EOF)
        {
            return LEXER_SKIP_SPACE;
        }

        if (indent <= lexer->logical_line_indent)
        {
            // Check correct error number - spec. doesn't say it
            lexer->error = LEXER_LEX_ERROR;
            return LEXER_SKIP_ERROR;
        }

        return LEXER_SKIP_SPACE;
    }
    if (lexer->line_has_token)
    {
        lexer->line_has_token = false;
        return LEXER_SKIP_LINE_END;
    }
    else
    {
        return LEXER_SKIP_SPACE;
    }
}

lexer_status_t lexer_status(void)
{
    lexer_status_t status = {.code = 0, .line = l.line, .col = l.col};

    switch (l.error)
    {
    case LEXER_NO_ERROR:
        break;
    case LEXER_LEX_ERROR:
        status.code = 1;
        break;
    case LEXER_READ_ERROR:
    case LEXER_ALLOC_ERROR:
        status.code = 99;
        break;
    }

    return status;
}
