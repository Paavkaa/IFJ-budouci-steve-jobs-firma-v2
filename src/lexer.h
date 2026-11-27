/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej, xpavelt00 - Tereza Pavelkova
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_LEXER_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_LEXER_H
#include <stdint.h>
#include <stdio.h>

/**
 * @file
 * @brief Public lexer interface: the token catalogue, the token struct and
 *        the calls the parser drives the scanner with.
 *
 * The lexer turns the source stream into tokens one at a time; the parser
 * never looks at characters. Indentation is turned into INDENT/DEDENT
 * tokens here, bracket continuations are glued into logical lines here,
 * and literals arrive already converted.
 *
 * TOKEN_ID and TOKEN_STRING_LIT carry an attr.str that the lexer allocates
 * and the parser frees.
 */

/*
 * AI review:
 *   prompt: "Compare token_type_t with the IFJ26 specification, including
 *   extensions. List spec elements without a token, tokens the spec does
 *   not define, and tokens the lexer never emits."
 */

/**
 * @brief Catalogue of every token the lexer can produce.
 *
 * The member comments carry the scanning rules the parser has to know:
 * which attribute is filled, who owns it, and where a character is read
 * as something other than what it looks like on its own.
 */
typedef enum
{
    /* identifiers */
    /**
     * @brief Identifier.
     *
     * [a-zA-Z_][a-zA-Z0-9_]*; attr.str, lexer allocates / parser frees.
     * **beware:** keywords come from a lookup; bare '_' -> error 1
     */
    TOKEN_ID,

    /* literals */
    /**
     * @brief Integer literal.
     *
     * "0" | [1-9][0-9]*, '_' between digits; attr.int_val.
     * **beware:** leading '0' -> error 1; '-' is a separate token
     */
    TOKEN_INT_LIT,

    /**
     * @brief Double literal.
     *
     * [int] '.' frac [exp] | int exp, optional 'd'/'D'; attr.dbl_val.
     * **beware:** exponent needs a digit; ".5" yes, "1." no
     */
    TOKEN_DOUBLE_LIT,

    /**
     * @brief String literal.
     *
     * "..." and """...""" alike; attr.str, lexer allocates / parser frees
     */
    TOKEN_STRING_LIT,

    /**
     * @brief Boolean literals.
     *
     * BOOLTHEN (Spec 5.2, p.10); exact lowercase "true"/"false" from the
     * keyword lookup, no payload - "True", "trueValue" stay TOKEN_ID (#145)
     */
    TOKEN_TRUE_LIT,
    TOKEN_FALSE_LIT, /**< as TOKEN_TRUE_LIT */

    /* keywords - base */
    TOKEN_DEF,
    TOKEN_DO,
    TOKEN_DOUBLE,
    TOKEN_ELSE,
    TOKEN_IF,
    TOKEN_IMPORT,
    TOKEN_INT,
    TOKEN_RETURN,
    TOKEN_STRING,
    TOKEN_THEN,
    TOKEN_UNIT,
    TOKEN_VAL,
    TOKEN_VAR,
    TOKEN_WHILE,

    /* keywords - extended */
    TOKEN_BOOLEAN,
    TOKEN_FOR,
    TOKEN_EXTENSION,
    // not implemented extensions
    TOKEN_CASE,
    TOKEN_CLASS,
    TOKEN_LIST,
    TOKEN_MATCH,
    TOKEN_TYPE,

    /* operators - exactly the lexemes in the precedence table */
    // above mul: logical NOT
    TOKEN_NOT, /**< BOOLTHEN only; bare '!' -> error 1 */
    // 2. priority: multiplication and division
    TOKEN_MUL, /**< also the prolog '*' */
    TOKEN_DIV, /**< **beware:** '/' vs '//' vs block comment */
    // 1. or 3. priority: arithmetic
    TOKEN_PLUS,
    TOKEN_MINUS, /**< unary and binary alike */
    // 4. priority: relational
    TOKEN_LT, /**< **beware:** '<' vs '<=' vs '<-' */
    TOKEN_LEQ,
    TOKEN_GT,
    TOKEN_GEQ,
    // 5. priority: equality
    TOKEN_EQ, /**< "==" */
    TOKEN_NEQ,
    // 6. priority: logical AND, OR
    TOKEN_AND, /**< BOOLTHEN only */
    TOKEN_OR,  /**< BOOLTHEN only */

    /* assignment */
    TOKEN_ASSIGN, /**< "=", not an expression operator */

    /* delimiters */
    TOKEN_LPAR,
    TOKEN_RPAR,
    TOKEN_COLON,
    TOKEN_COMMA,
    TOKEN_SEMICOLON,  /**< statement separator */
    TOKEN_DOT,        /**< punctuation only; "1.5" is one literal */
    TOKEN_LEFT_ARROW, /**< CONTROL only */
    /** a lone '_' (Spec 1.1, p.2): not an identifier but reserved for the
     * extensions, so no payload and no rule of the parser takes it (#187);
     * "_x" and "__" stay TOKEN_ID */
    TOKEN_UNDERSCORE,

    /* annotation */
    /**
     * @brief The \@main annotation, one token.
     *
     * **beware:** nothing between '@' and "main", no identifier char after
     * it ("@mains" -> error 1)
     */
    TOKEN_AT_MAIN,

    /* interpolated strings (INTERPOLATEDS, Spec 5.6, p.13, #146), no payload:
     *   INTERP_BEGIN (TEXT | $id | EXPR_BEGIN expr EXPR_END)* INTERP_END
     * TEXT is TOKEN_STRING_LIT, already decoded ("$$" -> '$'), never empty;
     * $id is TOKEN_ID at the position of the name; expr is ordinary tokens.
     * beware: nested strings and interpolations may occur inside expr */
    TOKEN_INTERP_BEGIN,      /* s" or s""" */
    TOKEN_INTERP_EXPR_BEGIN, /* ${ */
    TOKEN_INTERP_EXPR_END,   /* } */
    TOKEN_INTERP_END,        /* " or """ */

    /* structural tokens */
    /**
     * @brief End of input.
     *
     * **beware:** produced even without a trailing LF, after closing
     * DEDENTs
     */
    TOKEN_EOF,
    /**
     * @brief End of a logical line.
     *
     * **beware:** LF inside parentheses is whitespace; a comment is one
     * line end
     */
    TOKEN_NEWLINE,
    /**
     * @brief Block opened or closed by indentation; optional attr: level,
     * which the lexer currently leaves at 0.
     *
     * **beware:** no block inside parentheses; several DEDENTs at one
     * position
     */
    TOKEN_INDENT,
    TOKEN_DEDENT,

    /* sentinel */
    TOKEN_COUNT /**< not a token */
} token_type_t;

/**
 * @brief Token payload; which member is live follows from the type.
 *
 * The strings are malloc'd by the lexer and freed by the parser.
 */
typedef union
{
    char* str;       /**< TOKEN_ID, TOKEN_STRING_LIT */
    int64_t int_val; /**< TOKEN_INT_LIT */
    double dbl_val;  /**< TOKEN_DOUBLE_LIT */
    int level;       /**< TOKEN_INDENT, TOKEN_DEDENT */
} token_attr_t;

/**
 * @brief One token: what was recognised, its payload and where it starts.
 */
typedef struct
{
    token_type_t type; /**< what the scanner decided the lexeme is */
    token_attr_t attr; /**< payload, only for the types that carry one */
    int line;          /**< line number of the token, starts at 1 */
    int col;           /**< column number of the token, starts at 1 */
} token_t;

/**
 * @brief Keyword table, matched linearly by lexer_keyword_lookup().
 *
 * static, so every translation unit including this header gets its own
 * read-only copy. Base and extended keywords are all in here, whether or
 * not the extension is implemented.
 */
static const struct
{
    const char* word;
    token_type_t type;
} keywords[] = {
    {"def", TOKEN_DEF},
    {"do", TOKEN_DO},
    {"Double", TOKEN_DOUBLE},
    {"else", TOKEN_ELSE},
    {"if", TOKEN_IF},
    {"import", TOKEN_IMPORT},
    {"Int", TOKEN_INT},
    {"return", TOKEN_RETURN},
    {"String", TOKEN_STRING},
    {"then", TOKEN_THEN},
    {"Unit", TOKEN_UNIT},
    {"val", TOKEN_VAL},
    {"var", TOKEN_VAR},
    {"while", TOKEN_WHILE},
    {"Boolean", TOKEN_BOOLEAN},
    {"case", TOKEN_CASE},
    {"class", TOKEN_CLASS},
    {"extension", TOKEN_EXTENSION},
    {"for", TOKEN_FOR},
    {"List", TOKEN_LIST},
    {"match", TOKEN_MATCH},
    {"type", TOKEN_TYPE},
    /* not keywords but literals (BOOLTHEN), spelled like words all the same */
    {"true", TOKEN_TRUE_LIT},
    {"false", TOKEN_FALSE_LIT},
};

/**
 * @brief Operator table, scanned by lexer_scan_operator().
 *
 * The two-character lexemes come first so the longer form wins; the scan
 * only ever compares the first one or two characters.
 */
static const struct
{
    const char* lexeme;
    token_type_t type;
} operators[] = {
    {"==", TOKEN_EQ},         {"!=", TOKEN_NEQ},   {"<=", TOKEN_LEQ},
    {">=", TOKEN_GEQ},        {"&&", TOKEN_AND},   {"||", TOKEN_OR},
    {"<-", TOKEN_LEFT_ARROW},

    {"!", TOKEN_NOT},         {"*", TOKEN_MUL},    {"/", TOKEN_DIV},
    {"+", TOKEN_PLUS},        {"-", TOKEN_MINUS},  {"<", TOKEN_LT},
    {">", TOKEN_GT},          {"=", TOKEN_ASSIGN}, {"(", TOKEN_LPAR},
    {")", TOKEN_RPAR},        {":", TOKEN_COLON},  {",", TOKEN_COMMA},
    {";", TOKEN_SEMICOLON},   {".", TOKEN_DOT},
};

/**
 * The translator reads one program, so the lexer keeps a single private
 * instance. Its state is not part of this contract - see lexer_internal.h.
 */

/**
 * @brief Attaches the input stream and resets the lexer. May be called
 *        repeatedly.
 *
 * @param file stream to read; the lexer never closes it
 *
 * The scan buffer is reused when it is still allocated, so only a lexer
 * that was cleaned up allocates a fresh one. A failed allocation is not
 * reported here but through lexer_status().
 */
void lexer_init(FILE* file);
/**
 * @brief Releases everything lexer_init allocated. Does not close the
 *        stream.
 *
 * Afterwards the lexer can be lexer_init()-ed again; every position and
 * error state returns to its start-of-input value.
 */
void lexer_cleanup(void);
/**
 * @brief Returns the next token from the input stream.
 *
 * @return the next token, or TOKEN_EOF once the input is exhausted; after
 *         any lexical, read or allocation error every further call returns
 *         TOKEN_EOF too - lexer_status() tells the cases apart
 *
 * INDENT and DEDENT arrive one per call, so a line that closes several
 * blocks needs several calls before its first real token. TOKEN_ID and
 * TOKEN_STRING_LIT hand out an attr.str the caller frees.
 */
token_t lexer_next_token(void);

/**
 * @brief Verdict of the lexer, ready for the process exit code.
 */
typedef struct
{
    int code; /**< 0 fine, 1 lexical error, 99 read/allocation failure */
    int line; /**< source line the lexer had reached */
    int col;  /**< source column the lexer had reached */
} lexer_status_t;

/**
 * @brief Reports the current error state and position.
 *
 * @return code maps the internal error to the exit codes of the
 *         translator: 1 for a lexical error, 99 for a read or allocation
 *         failure, 0 while error-free; line and col give the source
 *         position the lexer had reached
 */
lexer_status_t lexer_status(void);

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_LEXER_H
