#ifndef IFJ_LEXER_INTERNAL_H
#define IFJ_LEXER_INTERNAL_H
#include <stdbool.h>
#include <stdio.h>

#include "lexer.h"

/**
 * @file
 * @brief Internal lexer contract: the scanner state, its error codes and
 *        the helpers lexer.c is built from.
 *
 * Not the interface the parser uses - that is lexer.h. This header lets a
 * caller drive the scanner directly, one lexeme at a time, on a lexer_t
 * it owns instead of the private instance in lexer.c.
 */

/**
 * @brief Why the lexer stopped, if it did.
 */
typedef enum
{
    LEXER_NO_ERROR,    /**< nothing has gone wrong so far */
    LEXER_READ_ERROR,  /**< getc failed on the input stream */
    LEXER_ALLOC_ERROR, /**< the scan buffer could not be (re)allocated */
    LEXER_LEX_ERROR    /**< the input is not valid IFJ26 */
} lexer_error_t;

/** @brief Open interpolated strings nested in each other's ${...}; more is
 *         error 99 */
#define LEXER_INTERP_MAX 32

/**
 * @brief One open interpolated string (INTERPOLATEDS, Spec 5.6, p.13, #146).
 */
typedef struct
{
    bool multiline; /**< s"""...""": raw text, LF allowed, closed by """ */
    bool in_expr;   /**< inside ${...}: ordinary tokens until the closing '}' */
    bool expr_tokens; /**< a token was produced in this ${...}; "${}" is error 1
                       */
    /** lexer paren_depth inside this ${...}, including the level the '${'
     * itself opened; ')' or '}' at another depth is unbalanced */
    size_t paren_depth;
} lexer_interp_t;

/**
 * @brief The whole state of one lexer.
 *
 * Invariants - hold before and after every reader operation:
 *   0 <= pos <= len <= cap
 *   buf[0]    = first character of the lexeme being scanned
 *   line, col = position of buf[0] in the source
 * Position moves only when a lexeme is committed, never on read or rewind.
 */
typedef struct
{
    FILE* file;          /**< attached stream, owned by the caller */
    char* buf;           /**< scan buffer: bytes read since the last commit */
    size_t cap;          /**< bytes allocated for buf */
    size_t len;          /**< bytes held in buf */
    size_t pos;          /**< bytes of buf the scanner has consumed */
    int line;            /**< line of buf[0], starts at 1 */
    int col;             /**< column of buf[0], starts at 1 */
    lexer_error_t error; /**< sticky; lexer_next_token refuses to read on it */

    /**
     * Logical line state (#25). A LF ends a logical line only at depth 0;
     * inside brackets it is plain whitespace (Spec 1.2, p.3).
     *   paren_depth         - open brackets not yet closed
     *   logical_line_indent - spaces before the first physical line of the
     *                         current logical line; a continuation line has
     *                         to be indented strictly deeper than this
     *   line_has_token      - whether a token was produced on this physical
     *                         line; a line without one is ignored entirely
     */
    size_t paren_depth;
    int logical_line_indent;
    bool line_has_token;
    /**
     * Indentation blocks (#26). IFJ26 has no braces, so a block is opened
     * by a deeper logical line and closed by a shallower one (Spec 1.2,
     * p.3).
     *   indent_stack  - open indentation levels; [0] is always 0 and the
     *                   values strictly increase, so the top is the current
     *                   level
     *   indent_depth  - entries in use, never below 1
     *   pending_dedent- DEDENTs still owed; one line may close several
     *                   levels but next_token returns one token per call
     *   line_start    - a logical line has begun and its indentation has
     *                   not been compared against the stack yet
     */
    int line_indent; /**< spaces measured before this line's first token */
    int indent_stack[1024]; /**< the Spec sets no limit, so a generous one */
    size_t indent_depth;
    int pending_dedent;
    bool line_start;
    /**
     * Interpolated strings (#146). The innermost open one decides how the
     * input is read: its text goes through lexer_scan_interp_text, its
     * ${...} through the ordinary scanners.
     *   interp       - open interpolated strings, innermost last
     *   interp_depth - entries in use
     */
    lexer_interp_t interp[LEXER_INTERP_MAX];
    size_t interp_depth;
} lexer_t;

/**
 * @brief Outcome a skip helper reports back to lexer_next_token().
 */
typedef enum
{
    LEXER_SKIP_NONE,     /**< nothing skipped: scan a token now */
    LEXER_SKIP_SPACE,    /**< input eaten, nothing to emit, keep going */
    LEXER_SKIP_LINE_END, /**< logical line ended: emit TOKEN_NEWLINE */
    LEXER_SKIP_ERROR     /**< lexer->error is set: stop */
} lexer_skip_t;

/**
 * @brief Resets *lexer and attaches the stream.
 *
 * Backs lexer_init, which uses the private instance. A failed allocation
 * sets lexer->error and leaves the rest of the state as it was.
 *
 * @param lexer state to (re)initialise; the caller owns the struct, so it
 *              must be zero-initialised before the first call - the
 *              allocation is skipped when buf is non-NULL
 * @param file  stream to read; not owned, not closed
 */
void lexer_state_init(lexer_t* lexer, FILE* file);

/**
 * @brief Frees the buffer and resets *lexer. Does not close the stream.
 *
 * Safe to call twice: buf goes to NULL and free() accepts that.
 *
 * @param lexer state to release, back to start-of-input values
 */
void lexer_state_cleanup(lexer_t* lexer);

/**
 * @brief Returns the next character of the input.
 *
 * Serves from the buffer first (that is how a rewind is undone), otherwise
 * reads the stream and appends; the buffer doubles when it fills up. EOF
 * is never stored in the buffer.
 *
 * @param lexer state to read from
 * @return the character itself, 0-255
 * @retval EOF  end of input OR a failure - check lexer->error to tell them
 *             apart
 */
int lexer_read_char(lexer_t* lexer);

/**
 * @brief Un-consumes the last n characters.
 *
 * They stay in the buffer, so the next reads serve them again. line/col
 * do not move back - position only advances on lexer_commit().
 *
 * @param lexer state to rewind
 * @param n     characters to hand back; must not exceed lexer->pos
 */
void lexer_rewind(lexer_t* lexer, size_t n);

/**
 * @brief Returns the n-th character ahead without consuming anything.
 *
 * Costs n reads and a rewind, so it is meant for short lookaheads.
 *
 * @param lexer state to look in
 * @param n     distance ahead; n == 1 is the character a read would return
 *              next
 * @return the character at that distance
 * @retval EOF if the input ends before n characters ahead
 */
int lexer_peek_char(lexer_t* lexer, size_t n);

/**
 * @brief The lexeme scanned so far, still inside the shared buffer.
 *
 * @param lexer  state to read
 * @param length receives the number of bytes consumed, i.e. lexer->pos
 * @return pointer to buf; the bytes belong to the lexer and stay valid
 *         only until the next lexer_commit() - copy out to keep them
 */
const char* lexer_lexeme(const lexer_t* lexer, size_t* length);

/**
 * @brief Commits the consumed prefix of the buffer.
 *
 * Advances line/col over it - LF counts towards line, everything else
 * towards col - and drops those bytes, so pos == 0 and the next scanner
 * again sees its own lexeme at buf[0].
 *
 * @param lexer state to commit
 */
void lexer_commit(lexer_t* lexer);

/**
 * @brief Matches word against the keyword table.
 *
 * @param word   identifier text; not NUL-terminated, so length rules
 * @param length its length in bytes
 * @param type   receives the keyword token type on a match
 * @return true if word is a keyword
 */
bool lexer_keyword_lookup(const char* word, size_t length, token_type_t* type);

/**
 * @brief Scans an identifier or a keyword starting at buf[0].
 *
 * A keyword fills attr.str with NULL; an identifier gets a malloc'd copy
 * the parser frees. A bare '_' is not an identifier. On error (lone '_',
 * failed allocation, input failure) lexer->error is set and the lexeme is
 * left uncommitted.
 *
 * @param lexer state with pos == 0 and no error pending (asserted)
 * @param token receives line/col plus type and attr.str
 */
void lexer_scan_identifier(lexer_t* lexer, token_t* token);

/**
 * @brief Scans a digit run with optional '_' separators between digits.
 *
 * Stops at the first character that cannot continue the run; that
 * character is already consumed and reported through last, so the caller
 * can branch on it and rewinds it when the lexeme ends there.
 *
 * @param lexer state to read from
 * @param last  receives the terminating character (EOF counts)
 * @return true if at least one digit was read and the run did not end on
 *         '_'; false means the caller is looking at a malformed number
 */
bool lexer_scan_digits(lexer_t* lexer, int* last);

/**
 * @brief Scans an integer or double literal starting at buf[0].
 *
 * Accepts the forms lexer.h documents for TOKEN_INT_LIT and
 * TOKEN_DOUBLE_LIT: optional fraction, optional exponent with optional
 * sign, optional d/D suffix once the value is a double. Digit separators
 * are stripped before conversion; a multi-digit integer with a leading '0'
 * and digits glued to an identifier are rejected; ERANGE from the
 * conversion is an error (for doubles only once the value became infinite,
 * underflow to a denormal passes). On any error nothing is committed.
 *
 * @param lexer state with pos == 0 and no error pending (asserted)
 * @param token receives line/col, the type, and int_val or dbl_val
 */
void lexer_scan_number(lexer_t* lexer, token_t* token);

/**
 * @brief Decodes one escape body character.
 *
 * @param c the character following the backslash
 * @return the character the escape stands for, EOF if c opens no known
 *         escape (recognised: backslash, double quote, n, r, t)
 */
int lexer_escape_value(int c);

/**
 * @brief Scans a string literal at buf[0], "..." or """...""".
 *
 * Single-quoted bodies resolve escapes and reject newlines; triple-quoted
 * bodies keep their text verbatim and may span lines. The delimiters are
 * not part of the value. An unterminated or badly escaped string sets
 * lexer->error and commits nothing.
 *
 * @param lexer state with pos == 0 and peek(1) == '"' (asserted)
 * @param token receives TOKEN_STRING_LIT and a malloc'd attr.str the
 *              parser frees
 */
void lexer_scan_string(lexer_t* lexer, token_t* token);

/**
 * @brief s" or s""" at the current position: TOKEN_INTERP_BEGIN, opens a
 *        frame.
 */
void lexer_scan_interp_begin(lexer_t* lexer, token_t* token);

/**
 * @brief Next token of the text of the innermost interpolated string.
 *
 * A chunk of text (TOKEN_STRING_LIT, decoded, "$$" as '$'), $id (TOKEN_ID),
 * '${' (TOKEN_INTERP_EXPR_BEGIN) or the closing quotes (TOKEN_INTERP_END).
 */
void lexer_scan_interp_text(lexer_t* lexer, token_t* token);

/**
 * @brief Scans an operator, a delimiter or the \@main annotation.
 *
 * '@' goes to the annotation scanner; otherwise the operators[] table is
 * tried in order, two-character lexemes first, so the longer form wins.
 *
 * @param lexer state with pos == 0 and no error pending (asserted)
 * @param token receives line/col and the type; attr.str is NULL
 * @return true when a lexeme matched; false sets lexer->error
 */
bool lexer_scan_operator(lexer_t* lexer, token_t* token);

/**
 * @brief Eats a comment sitting in front of the next token.
 *
 * A // comment runs to the end of the line. Block comments nest and must
 * close before EOF; one that spans lines may be followed by nothing but
 * spaces and tabs up to that line's end - any other text is an error.
 * Both forms leave the LF in the stream on purpose, so lexer_next_token()
 * can route it through lexer_skip_line_end().
 *
 * @param lexer state with pos == 0 and no error pending (asserted)
 * @retval LEXER_SKIP_NONE     no comment here
 * @retval LEXER_SKIP_SPACE    block comment that ended mid-line
 * @retval LEXER_SKIP_LINE_END comment ran to the end of its line
 * @retval LEXER_SKIP_ERROR    unterminated block, or text after a
 *                             multi-line block comment
 */
lexer_skip_t lexer_skip_comment(lexer_t* lexer);

/**
 * @brief Records a produced token for the logical-line bookkeeping.
 *
 * The first token of a physical line fixes logical_line_indent from the
 * measured indentation; '(' and ')' move paren_depth and an unmatched ')'
 * is an error.
 *
 * @param lexer state to update
 * @param token token just produced; only its type is read
 */
void lexer_note_token(lexer_t* lexer, const token_t* token);

/**
 * @brief Consumes the LF at the cursor and decides what it means.
 *
 * At depth 0 an LF ends the logical line only if a token was produced on
 * the physical line; a blank line is just whitespace. Inside brackets the
 * LF is whitespace too, but the continuation line has to be indented
 * strictly deeper than the logical line started at.
 *
 * @param lexer state positioned at a LF
 * @retval LEXER_SKIP_LINE_END the logical line ended: emit TOKEN_NEWLINE
 * @retval LEXER_SKIP_SPACE    keep reading, nothing to emit
 * @retval LEXER_SKIP_ERROR    continuation indented too little (the error
 *                             number is still unverified against the spec)
 */
lexer_skip_t lexer_skip_line_end(lexer_t* lexer);
#endif // IFJ_LEXER_INTERNAL_H
