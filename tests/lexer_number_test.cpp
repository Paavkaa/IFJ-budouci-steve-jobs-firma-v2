#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>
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

class LexerFixture : public ::testing::Test
{
  protected:
    // Zero-initialised on purpose: lexer_state_init decides whether to allocate
    // by testing buf against NULL, so an indeterminate struct would be read.
    lexer_t lex{};
    FILE* stream = nullptr;

    // Re-openable, which is what lets the table-driven tests loop: the buffer
    // survives and the position is reset ("may be called repeatedly").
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
};

// '_' is only legal between two digits (Spec §1.1, p.2). The run consumes the
// character that ends it, which is what *last reports.

using ScanDigitsTest = LexerFixture;

TEST_F(ScanDigitsTest, ConsumesAPlainRunAndReportsTheTerminator)
{
    Open("123x");
    int last = 0;

    EXPECT_TRUE(lexer_scan_digits(&lex, &last));
    EXPECT_EQ(last, 'x');
    EXPECT_EQ(lex.pos, 4u); // the terminator is consumed, not rewound
}

TEST_F(ScanDigitsTest, AcceptsUnderscoresBetweenDigits)
{
    const struct
    {
        const char* input;
        int last;
    } cases[] = {
        {"1_000;", ';'},
        {"1__0 ", ' '}, // decision 3: repeated underscores are accepted
        {"1_2_3)", ')'},
    };
    for (const auto& c : cases)
    {
        Open(c.input);
        int last = 0;
        EXPECT_TRUE(lexer_scan_digits(&lex, &last)) << c.input;
        EXPECT_EQ(last, c.last) << c.input;
    }
}

TEST_F(ScanDigitsTest, RejectsARunEndingOnAnUnderscore)
{
    for (const char* input : {"1_", "1_x", "1_ ", "1__"})
    {
        Open(input);
        int last = 0;
        EXPECT_FALSE(lexer_scan_digits(&lex, &last)) << input;
    }
}

TEST_F(ScanDigitsTest, RejectsAnEmptyRun)
{
    // A leading '_' is not part of a number - "_5" is an identifier (#20).
    Open("_5");
    int last = 0;
    EXPECT_FALSE(lexer_scan_digits(&lex, &last));
    EXPECT_EQ(last, '_');

    Open("");
    EXPECT_FALSE(lexer_scan_digits(&lex, &last));
    EXPECT_EQ(last, EOF);
}

// EOF never advances the position, so a run ending at end of input must still
// be reported as complete.
TEST_F(ScanDigitsTest, AcceptsARunEndingAtEndOfInput)
{
    Open("7");
    int last = 0;

    EXPECT_TRUE(lexer_scan_digits(&lex, &last));
    EXPECT_EQ(last, EOF);
    EXPECT_EQ(lex.error, LEXER_NO_ERROR);
}

class ScanNumberTest : public LexerFixture
{
  protected:
    void ExpectInt(const std::string& text, int32_t value)
    {
        Open(text);
        token_t token{};
        lexer_scan_number(&lex, &token);
        ASSERT_EQ(lex.error, LEXER_NO_ERROR) << text;
        EXPECT_EQ(token.type, TOKEN_INT_LIT) << text;
        EXPECT_EQ(token.attr.int_val, value) << text;
        EXPECT_EQ(lex.pos, 0u) << text; // committed
    }

    void ExpectDouble(const std::string& text, double value)
    {
        Open(text);
        token_t token{};
        lexer_scan_number(&lex, &token);
        ASSERT_EQ(lex.error, LEXER_NO_ERROR) << text;
        EXPECT_EQ(token.type, TOKEN_DOUBLE_LIT) << text;
        EXPECT_DOUBLE_EQ(token.attr.dbl_val, value) << text;
        EXPECT_EQ(lex.pos, 0u) << text;
    }

    // The reader is left on the offending lexeme, so lex.pos is deliberately
    // not asserted - only the error code is part of the contract.
    void ExpectLexError(const std::string& text)
    {
        Open(text);
        token_t token{};
        lexer_scan_number(&lex, &token);
        EXPECT_EQ(lex.error, LEXER_LEX_ERROR) << text;
    }
};

TEST_F(ScanNumberTest, ScansIntLiterals)
{
    ExpectInt("0", 0);
    ExpectInt("7", 7);
    ExpectInt("42", 42);
    ExpectInt("1_000_000", 1000000);
    ExpectInt("2147483647", 2147483647); // Int is 32bit (Spec §1.3, p.4)
}

TEST_F(ScanNumberTest, ScansDoubleLiteralsWithAFractionalPart)
{
    ExpectDouble("1.5", 1.5);
    ExpectDouble("0.1", 0.1);
    ExpectDouble(".5", 0.5); // the integer part is optional (Spec §1.1, p.2)
    ExpectDouble("1_000.000_1", 1000.0001);
}

TEST_F(ScanNumberTest, ScansDoubleLiteralsWithAnExponent)
{
    ExpectDouble("1e3", 1000.0);
    ExpectDouble("1E3", 1000.0);
    ExpectDouble("1e+3", 1000.0);
    ExpectDouble("1e-3", 0.001);
    ExpectDouble("1.0e3", 1000.0);
    ExpectDouble("1.5e-2", 0.015);
    ExpectDouble("1e1_0", 1e10);
}

TEST_F(ScanNumberTest, AcceptsTheOptionalDoubleSuffix)
{
    ExpectDouble("1.5d", 1.5);
    ExpectDouble("1.5D", 1.5);
    ExpectDouble("1e3d", 1000.0);
    ExpectDouble(".5e-2D", 0.005);
}

// --- decision-locking tests ---------------------------------------------
// These four pin down readings of an underdetermined spec. Changing any of
// them is a team decision, not a refactor - see the table in #21.

// Decision 2: "nenulový literál nesmí začínat nulou" is stated for the Int
// literal only; the Double rule just says "celá část je sekvence číslic".
TEST_F(ScanNumberTest, AcceptsALeadingZeroInTheIntegerPartOfADouble)
{
    ExpectDouble("00.5", 0.5);
    ExpectDouble("007e2", 700.0);
}

// Decision 3: the spec says "podtržítka" (plural) between two digits.
TEST_F(ScanNumberTest, AcceptsRepeatedUnderscoresBetweenDigits)
{
    ExpectInt("1__0", 10);
    ExpectDouble("1.0__5", 1.05);
}

// Decision 1: Spec §1.1, p.2 waives the range check Scala does, and over-
// /underflow is explicitly untested - so only the absence of an error is
// asserted, never the resulting value.
TEST_F(ScanNumberTest, DoesNotCheckTheIntRange)
{
    Open("2147483648");
    token_t token{};

    lexer_scan_number(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_EQ(token.type, TOKEN_INT_LIT);
}

// Decision 5: "1d", "0x10", "123abc" are malformed literals, not a literal
// followed by an identifier. Hexadecimal is not supported (Spec §1.1, p.2).
TEST_F(ScanNumberTest, RejectsAnIdentifierCharacterDirectlyAfterALiteral)
{
    for (const char* input :
         {"1d", "1D", "0x10", "0b1", "123abc", "1.5f", "1e3f", "1_000L"})
    {
        ExpectLexError(input);
    }
}

TEST_F(ScanNumberTest, RejectsALeadingZeroInAnIntLiteral)
{
    for (const char* input : {"00", "01", "0_1", "0123"})
    {
        ExpectLexError(input);
    }
}

TEST_F(ScanNumberTest, RejectsAnUnderscoreNotBetweenDigits)
{
    for (const char* input :
         {"1_", "1_ ", "1_)", "1._5", ".5_", "1e_5", "1.5_"})
    {
        ExpectLexError(input);
    }
}

// The fractional part is mandatory once the '.' is there - "{}" in Spec §1.1.
TEST_F(ScanNumberTest, RejectsAMissingFractionalPart)
{
    for (const char* input : {"1.", "1. ", "0."})
    {
        ExpectLexError(input);
    }
}

// "za kterým ... musí následovat alespoň jedna číslice" (Spec §1.1, p.2)
TEST_F(ScanNumberTest, RejectsAnExponentWithoutDigits)
{
    for (const char* input : {"1e", "1E", "1e+", "1e-", "1E-", "1.5e", "1.5e+"})
    {
        ExpectLexError(input);
    }
}

// A dot with a letter after it belongs to a member, not to the literal:
// 3.toString is the Int 3 followed by '.' (Spec 1.1, p.2, #194).
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #194, "Lex an Int literal followed by a member as Int and a
 *   dot"
 */
TEST_F(ScanNumberTest, EndsAnIntLiteralBeforeTheDotOfAMember)
{
    for (const char* input : {"3.toString", "42.length", "7.E"})
    {
        Open(input);
        token_t token{};

        lexer_scan_number(&lex, &token);
        ASSERT_EQ(lex.error, LEXER_NO_ERROR) << input;
        EXPECT_EQ(token.type, TOKEN_INT_LIT) << input;
        EXPECT_EQ(lexer_peek_char(&lex, 1), '.') << input;
    }
}

// --- reader interaction --------------------------------------------------

TEST_F(ScanNumberTest, StopsAtTheFirstCharacterThatIsNotPartOfTheLiteral)
{
    Open("42)");
    token_t token{};

    lexer_scan_number(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_EQ(token.attr.int_val, 42);
    EXPECT_EQ(lexer_peek_char(&lex, 1), ')');
}

// Maximal munch stops after "1.5"; the trailing ".5" is the next caller's
// problem, and the parser is the one that rejects the pair (decision 6).
TEST_F(ScanNumberTest, LeavesTheFollowingInputUntouched)
{
    Open("1.5.5");
    token_t token{};

    lexer_scan_number(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_EQ(token.type, TOKEN_DOUBLE_LIT);
    EXPECT_DOUBLE_EQ(token.attr.dbl_val, 1.5);

    std::string rest;
    for (int c; (c = lexer_read_char(&lex)) != EOF;)
    {
        rest.push_back(static_cast<char>(c));
    }
    EXPECT_EQ(rest, ".5");
    EXPECT_EQ(lex.error, LEXER_NO_ERROR);
}

TEST_F(ScanNumberTest, ScansALiteralEndingAtEndOfInput)
{
    Open("1.5e3");
    token_t token{};

    lexer_scan_number(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_DOUBLE_EQ(token.attr.dbl_val, 1500.0);
    EXPECT_EQ(lexer_read_char(&lex), EOF);
    EXPECT_EQ(lex.error, LEXER_NO_ERROR);
}

// The token carries the position of its first character - lexer_commit moves
// line/col past the lexeme.
TEST_F(ScanNumberTest, ReportsThePositionOfTheFirstCharacter)
{
    Open("  \n  42");

    // Stand in for the driver: consume and commit the leading whitespace.
    for (int i = 0; i < 5; i++)
    {
        ASSERT_NE(lexer_read_char(&lex), EOF);
    }
    lexer_commit(&lex);
    ASSERT_EQ(lex.line, 2);
    ASSERT_EQ(lex.col, 3);

    token_t token{};
    lexer_scan_number(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_EQ(token.line, 2);
    EXPECT_EQ(token.col, 3);
    EXPECT_EQ(token.attr.int_val, 42);
}

// Forces the reader buffer to grow mid-lexeme and strips underscores across
// the realloc - a lexeme pointer taken before the last read would dangle.
TEST_F(ScanNumberTest, ScansALiteralLongerThanTheInitialBuffer)
{
    std::string fraction;
    std::string expected_fraction;
    for (int i = 0; i < 700; i++)
    {
        fraction += "1_";
        expected_fraction += "1";
    }
    fraction += "1";
    expected_fraction += "1";

    Open("0." + fraction);
    token_t token{};

    lexer_scan_number(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_EQ(token.type, TOKEN_DOUBLE_LIT);
    EXPECT_DOUBLE_EQ(token.attr.dbl_val,
                     strtod(("0." + expected_fraction).c_str(), nullptr));
}

} // namespace
