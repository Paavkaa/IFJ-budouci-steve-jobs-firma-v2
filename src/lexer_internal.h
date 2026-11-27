#ifndef IFJ_LEXER_INTERNAL_H
#define IFJ_LEXER_INTERNAL_H
#include <stdbool.h>
#include <stdio.h>

#include "lexer.h"

typedef enum
{
    LEXER_NO_ERROR,
    LEXER_READ_ERROR,
    LEXER_ALLOC_ERROR,
    LEXER_LEX_ERROR
} lexer_error_t;

/* Open interpolated strings nested in each other's ${...}; more is error 99 */
#define LEXER_INTERP_MAX 32

/* One open interpolated string (INTERPOLATEDS, Spec 5.6, p.13, #146)
 *   multiline   - s"""...""": raw text, LF allowed, closed by """
 *   in_expr     - inside ${...}: ordinary tokens until the closing '}'
 *   expr_tokens - a token was produced in this ${...}; "${}" is error 1
 *   paren_depth - lexer paren_depth inside this ${...}, including the level
 *                 the '${' itself opened; ')' or '}' at another depth is
 *                 unbalanced */
typedef struct
{
    bool multiline;
    bool in_expr;
    bool expr_tokens;
    size_t paren_depth;
} lexer_interp_t;

/* Invariants - hold before and after every reader operation:
 *   0 <= pos <= len <= cap
 *   buf[0]    = first character of the lexeme being scanned
 *   line, col = position of buf[0] in the source
 * Position moves only when a lexeme is committed, never on read or rewind. */
typedef struct
{
    FILE* file;
    char* buf;
    size_t cap;
    size_t len;
    size_t pos;
    int line;
    int col;
    lexer_error_t error;

    /* Logical line state (#25). A LF ends a logical line only at depth 0;
     * inside brackets it is plain whitespace (Spec 1.2, p.3).
     *   paren_depth         - open brackets not yet closed
     *   logical_line_indent - spaces before the first physical line of the
     *                         current logical line; a continuation line has
     *                         to be indented strictly deeper than this
     *   line_has_token      - whether a token was produced on this physical
     *                         line; a line without one is ignored entirely */
    size_t paren_depth;
    int logical_line_indent;
    bool line_has_token;
    /* Indentation blocks (#26). IFJ26 has no braces, so a block is opened by a
     * deeper logical line and closed by a shallower one (Spec 1.2, p.3).
     *   indent_stack  - open indentation levels; [0] is always 0 and the values
     *                   strictly increase, so the top is the current level
     *   indent_depth  - entries in use, never below 1
     *   pending_dedent- DEDENTs still owed; one line may close several levels
     *                   but next_token returns one token per call
     *   line_start    - a logical line has begun and its indentation has not
     *                   been compared against the stack yet */
    int line_indent;
    int indent_stack[1024]; /* the Spec sets no limit, so a generous one */
    size_t indent_depth;
    int pending_dedent;
    bool line_start;
    /* Interpolated strings (#146). The innermost open one decides how the
     * input is read: its text goes through lexer_scan_interp_text, its
     * ${...} through the ordinary scanners.
     *   interp       - open interpolated strings, innermost last
     *   interp_depth - entries in use */
    lexer_interp_t interp[LEXER_INTERP_MAX];
    size_t interp_depth;
} lexer_t;

typedef enum
{
    LEXER_SKIP_NONE,
    LEXER_SKIP_SPACE,
    LEXER_SKIP_LINE_END,
    LEXER_SKIP_ERROR
} lexer_skip_t;

/* Resets *lexer and attaches the stream. The caller owns the struct, so it
 * must be zero-initialised before the first call - the allocation is skipped
 * when buf is non-NULL. Backs lexer_init, which uses the private instance. */
void lexer_state_init(lexer_t* lexer, FILE* file);

/* Frees the buffer and resets *lexer. Does not close the stream. */
void lexer_state_cleanup(lexer_t* lexer);

/* Returns the next character of the input:
 *   0-255  the character itself
 *   EOF    end of input OR a failure - check lexer->error to tell them apart
 * Serves from the buffer first (that is how a rewind is undone), otherwise
 * reads the stream and appends. EOF is never stored in the buffer. */
int lexer_read_char(lexer_t* lexer);

/* Un-consumes the last n characters. They stay in the buffer, so the next
 * reads serve them again. n must not exceed lexer->pos. */
void lexer_rewind(lexer_t* lexer, size_t n);

/* Returns the n-th character ahead without consuming anything; n == 1 is the
 * character a read would return next. Returns EOF when the input ends first.
 * Costs n reads and a rewind, so it is meant for short lookaheads. */
int lexer_peek_char(lexer_t* lexer, size_t n);

const char* lexer_lexeme(const lexer_t* lexer, size_t* length);

void lexer_commit(lexer_t* lexer);

bool lexer_keyword_lookup(const char* word, size_t length, token_type_t* type);

void lexer_scan_identifier(lexer_t* lexer, token_t* token);

bool lexer_scan_digits(lexer_t* lexer, int* last);

void lexer_scan_number(lexer_t* lexer, token_t* token);

int lexer_escape_value(int c);

void lexer_scan_string(lexer_t* lexer, token_t* token);

/* s" or s""" at the current position: TOKEN_INTERP_BEGIN, opens a frame */
void lexer_scan_interp_begin(lexer_t* lexer, token_t* token);

/* Next token of the text of the innermost interpolated string: a chunk of
 * text (TOKEN_STRING_LIT, decoded, "$$" as '$'), $id (TOKEN_ID), '${'
 * (TOKEN_INTERP_EXPR_BEGIN) or the closing quotes (TOKEN_INTERP_END) */
void lexer_scan_interp_text(lexer_t* lexer, token_t* token);

bool lexer_scan_operator(lexer_t* lexer, token_t* token);

lexer_skip_t lexer_skip_comment(lexer_t* lexer);

void lexer_note_token(lexer_t* lexer, const token_t* token);

lexer_skip_t lexer_skip_line_end(lexer_t* lexer);
#endif // IFJ_LEXER_INTERNAL_H
