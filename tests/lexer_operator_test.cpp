// Operators, punctuation and the @main annotation (#23).
// Token-level lexing (input -> token sequence) belongs to #28.
//
// Every case checks the input left behind as well as the token: for a maximal
// munch scanner, "what did it not eat" is half the contract.
#include <gtest/gtest.h>

#include <cstdlib>
#include <string>

extern "C"
{
#include "../src/lexer.h"
#include "../src/lexer_internal.h"
}

namespace
{

FILE* StreamOf(const std::string& text)
{
    FILE* stream = tmpfile();
    EXPECT_NE(stream, nullptr);
    fwrite(text.data(), 1, text.size(), stream);
    rewind(stream);
    return stream;
}

// The operator tokens are a contiguous run in token_type_t; TOKEN_AT_MAIN sits
// outside it because the annotation is scanned separately.
constexpr int kOperatorTableSize = TOKEN_LEFT_ARROW - TOKEN_NOT + 1;

class ScanOperatorTest : public ::testing::Test
{
  protected:
    // Zero-initialised on purpose: lexer_state_init decides whether to allocate
    // by testing buf against NULL, so an indeterminate struct would be read.
    lexer_t lex{};
    FILE* stream = nullptr;

    void Open(const std::string& text)
    {
        Close();
        stream = StreamOf(text);
        lexer_state_init(&lex, stream);
        ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    }

    void Close()
    {
        if (stream != nullptr)
        {
            fclose(stream);
            stream = nullptr;
        }
    }

    void TearDown() override
    {
        lexer_state_cleanup(&lex);
        Close();
    }

    std::string Drain()
    {
        std::string rest;
        for (int c; (c = lexer_read_char(&lex)) != EOF;)
        {
            rest.push_back(static_cast<char>(c));
        }
        return rest;
    }

    // No operator allocates anything, so there is deliberately no free here -
    // attr.str staying NULL is part of the contract, not an accident.
    void ExpectOperator(const std::string& input, token_type_t type,
                        const std::string& rest)
    {
        Open(input);
        token_t token{};

        ASSERT_TRUE(lexer_scan_operator(&lex, &token)) << input;
        EXPECT_EQ(token.type, type) << input;
        EXPECT_EQ(token.attr.str, nullptr) << input;
        EXPECT_EQ(lex.error, LEXER_NO_ERROR) << input;
        EXPECT_EQ(lex.pos, 0u) << input; // committed
        EXPECT_EQ(Drain(), rest) << input;
    }

    void ExpectLexError(const std::string& input)
    {
        Open(input);
        token_t token{};

        EXPECT_FALSE(lexer_scan_operator(&lex, &token)) << input;
        EXPECT_EQ(lex.error, LEXER_LEX_ERROR) << input;
    }
};

// --- the whole inventory -------------------------------------------------

TEST_F(ScanOperatorTest, ScansEveryOperatorAndPunctuationMark)
{
    const struct
    {
        const char* input;
        token_type_t type;
    } cases[] = {
        {"==", TOKEN_EQ},         {"!=", TOKEN_NEQ},      {"<=", TOKEN_LEQ},
        {">=", TOKEN_GEQ},        {"&&", TOKEN_AND},      {"||", TOKEN_OR},
        {"<-", TOKEN_LEFT_ARROW}, {"!", TOKEN_NOT},       {"*", TOKEN_MUL},
        {"/", TOKEN_DIV},         {"+", TOKEN_PLUS},      {"-", TOKEN_MINUS},
        {"<", TOKEN_LT},          {">", TOKEN_GT},        {"=", TOKEN_ASSIGN},
        {"(", TOKEN_LPAR},        {")", TOKEN_RPAR},      {":", TOKEN_COLON},
        {",", TOKEN_COMMA},       {";", TOKEN_SEMICOLON}, {".", TOKEN_DOT},
    };
    ASSERT_EQ(static_cast<int>(sizeof cases / sizeof cases[0]),
              kOperatorTableSize);

    for (const auto& c : cases)
    {
        ExpectOperator(c.input, c.type, "");
    }
}

// Catches the table drifting from the enum: an operator token with no lexeme,
// or two lexemes mapped onto the same token by a copy-paste slip.
TEST_F(ScanOperatorTest, CoversEveryOperatorTokenExactlyOnce)
{
    const char* const lexemes[] = {
        "==", "!=", "<=", ">=", "&&", "||", "<-", "!", "*", "/", "+",
        "-",  "<",  ">",  "=",  "(",  ")",  ":",  ",", ";", ".",
    };
    ASSERT_EQ(static_cast<int>(sizeof lexemes / sizeof lexemes[0]),
              kOperatorTableSize);

    int seen[kOperatorTableSize] = {};
    for (const char* lexeme : lexemes)
    {
        Open(lexeme);
        token_t token{};
        ASSERT_TRUE(lexer_scan_operator(&lex, &token)) << lexeme;
        ASSERT_GE(static_cast<int>(token.type), static_cast<int>(TOKEN_NOT))
            << lexeme;
        ASSERT_LE(static_cast<int>(token.type),
                  static_cast<int>(TOKEN_LEFT_ARROW))
            << lexeme;
        seen[token.type - TOKEN_NOT]++;
    }
    for (int i = 0; i < kOperatorTableSize; i++)
    {
        EXPECT_EQ(seen[i], 1) << "token " << static_cast<int>(TOKEN_NOT) + i;
    }
}

// --- maximal munch -------------------------------------------------------

TEST_F(ScanOperatorTest, PrefersTheLongerLexeme)
{
    ExpectOperator("==", TOKEN_EQ, "");
    ExpectOperator("<=", TOKEN_LEQ, "");
    ExpectOperator(">=", TOKEN_GEQ, "");
    ExpectOperator("!=", TOKEN_NEQ, "");
    ExpectOperator("<-", TOKEN_LEFT_ARROW, "");
    ExpectOperator("&&", TOKEN_AND, "");
    ExpectOperator("||", TOKEN_OR, "");
}

TEST_F(ScanOperatorTest, StopsAtOneCharacterWhenTheSecondDoesNotMatch)
{
    ExpectOperator("=x", TOKEN_ASSIGN, "x");
    ExpectOperator("<x", TOKEN_LT, "x");
    ExpectOperator(">x", TOKEN_GT, "x");
    ExpectOperator("< =", TOKEN_LT,
                   " ="); // a space breaks the two-character lexeme
    ExpectOperator("- -", TOKEN_MINUS, " -");
}

// A single character lexeme at the very end of the input: the second peek
// returns EOF, which must simply fail to match any two-character entry.
TEST_F(ScanOperatorTest, ScansASingleCharacterLexemeAtEndOfInput)
{
    ExpectOperator("=", TOKEN_ASSIGN, "");
    ExpectOperator("<", TOKEN_LT, "");
    ExpectOperator("!", TOKEN_NOT, "");
    ExpectOperator("+", TOKEN_PLUS, "");
}

// Decision in #23: "=>" and "++" have no token of their own (they belong to
// LAMBDAS/ALGEBDT and LISTS), so they split into the lexemes that do exist and
// the parser is the one that rejects the pair with error 2.
TEST_F(ScanOperatorTest, SplitsLexemesThatHaveNoTokenOfTheirOwn)
{
    ExpectOperator("=>", TOKEN_ASSIGN, ">");
    ExpectOperator("++", TOKEN_PLUS, "+");
    ExpectOperator("--", TOKEN_MINUS, "-");
    ExpectOperator("**", TOKEN_MUL, "*");
    ExpectOperator("*/", TOKEN_MUL, "/"); // a stray block-comment close
    ExpectOperator("<--", TOKEN_LEFT_ARROW, "-");
    ExpectOperator("===", TOKEN_EQ, "=");
}

// --- punctuation ---------------------------------------------------------

TEST_F(ScanOperatorTest, ScansPunctuationInSequence)
{
    // Repeated calls work because a committed lexeme leaves pos back at 0.
    // "()" is two tokens - the Unit literal has no token of its own, the
    // parser recognises the pair (Spec §1.1, p.3).
    Open("(),;:");
    const token_type_t expected[] = {TOKEN_LPAR, TOKEN_RPAR, TOKEN_COMMA,
                                     TOKEN_SEMICOLON, TOKEN_COLON};

    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; i++)
    {
        token_t token{};
        ASSERT_TRUE(lexer_scan_operator(&lex, &token)) << i;
        EXPECT_EQ(token.type, expected[i]) << i;
        EXPECT_EQ(token.col, static_cast<int>(i) + 1) << i;
    }
    EXPECT_EQ(lexer_read_char(&lex), EOF);
}

// The prolog is "import ifj26.*" (Spec §2, p.4), so '.' and '*' are lexemes of
// the base language, not just of some extension.
//
// '.' followed by a digit is a Double literal and the driver routes it to
// lexer_scan_number instead (#21, decision 7) - this scanner is never asked
// about ".5", so that case is deliberately not exercised here.
TEST_F(ScanOperatorTest, ScansTheDotAndStarOfTheProlog)
{
    ExpectOperator(".*", TOKEN_DOT, "*");
    ExpectOperator(".)", TOKEN_DOT, ")");
    ExpectOperator("*", TOKEN_MUL, "");
}

// '/' reaches this scanner only when it is really a division; "//" and "/*" are
// comments and the driver routes them to #24. That boundary is why there is no
// test here for "//" - its behaviour in this function is unspecified.
TEST_F(ScanOperatorTest, ScansDivisionWhenItIsNotAComment)
{
    ExpectOperator("/", TOKEN_DIV, "");
    ExpectOperator("/x", TOKEN_DIV, "x");
    ExpectOperator("/ /", TOKEN_DIV, " /");
}

// --- the @main annotation ------------------------------------------------

TEST_F(ScanOperatorTest, ScansTheAnnotation)
{
    ExpectOperator("@main", TOKEN_AT_MAIN, "");
    ExpectOperator("@main ", TOKEN_AT_MAIN, " ");
    ExpectOperator("@main\n", TOKEN_AT_MAIN, "\n");
    ExpectOperator("@main(", TOKEN_AT_MAIN, "(");
    // Spec §2, p.4 - the annotation may share a line with def.
    ExpectOperator("@main def", TOKEN_AT_MAIN, " def");
}

// "Znak @ se v jiném kontextu nepoužívá, mezi ním a klíčovým slovem main nesmí
// být žádný znak" (Spec §2, p.4). No identifier character may follow either,
// so "@mains" is a malformed lexeme rather than @main plus an identifier.
TEST_F(ScanOperatorTest, RejectsAMalformedAnnotation)
{
    for (const char* input :
         {"@", "@ main", "@\tmain", "@Main", "@MAIN", "@mai", "@mains",
          "@main1", "@main_", "@@main", "@def"})
    {
        ExpectLexError(input);
    }
}

// --- unknown characters --------------------------------------------------

// This scanner is the last arm of the driver's dispatch, so it owns
// "Neznámý znak ... vede na lexikální chybu 1" (Spec §1.1, p.3).
TEST_F(ScanOperatorTest, RejectsAnUnknownCharacter)
{
    for (const char* input :
         {"{", "}", "[", "]", "%", "#", "$", "^", "~", "?", "'", "\\", "`"})
    {
        ExpectLexError(input);
    }
}

// A single '&' or '|' must fail while "&&" and "||" succeed - the one genuinely
// non-obvious pair in the whole inventory.
TEST_F(ScanOperatorTest, RejectsHalfOfALogicalOperator)
{
    ExpectLexError("&");
    ExpectLexError("&x");
    ExpectLexError("|");
    ExpectLexError("|x");
}

// --- position ------------------------------------------------------------

TEST_F(ScanOperatorTest, ReportsThePositionOfTheFirstCharacter)
{
    Open("  \n  ==");

    // Stand in for the driver: consume and commit the leading whitespace.
    for (int i = 0; i < 5; i++)
    {
        ASSERT_NE(lexer_read_char(&lex), EOF);
    }
    lexer_commit(&lex);
    ASSERT_EQ(lex.line, 2);
    ASSERT_EQ(lex.col, 3);

    token_t token{};
    ASSERT_TRUE(lexer_scan_operator(&lex, &token));
    EXPECT_EQ(token.type, TOKEN_EQ);
    EXPECT_EQ(token.line, 2);
    EXPECT_EQ(token.col, 3);
    EXPECT_EQ(lex.col, 5); // the lexeme is two characters wide
}

TEST_F(ScanOperatorTest, ReportsThePositionOfAMalformedAnnotation)
{
    Open("\n@mains");
    ASSERT_NE(lexer_read_char(&lex), EOF);
    lexer_commit(&lex);

    token_t token{};
    EXPECT_FALSE(lexer_scan_operator(&lex, &token));
    EXPECT_EQ(lex.error, LEXER_LEX_ERROR);
    EXPECT_EQ(token.line, 2);
    EXPECT_EQ(token.col, 1);
}

} // namespace
