// String and multiline string literals (#22).
// Token-level lexing (input -> token sequence) belongs to #28.
//
// Inputs are written as raw string literals - R"S(...)S" - so that the test
// source shows the bytes the lexer actually sees. Expected values are ordinary
// C++ strings, because they are the decoded result.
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

// --- escape sequences ----------------------------------------------------
// A pure function - the single place that knows which escapes IFJ26 has. Used
// both as the validator during the scan and as the converter while decoding.

TEST(EscapeValue, DecodesTheFiveSupportedSequences)
{
    EXPECT_EQ(lexer_escape_value('\\'), '\\');
    EXPECT_EQ(lexer_escape_value('"'), '"');
    EXPECT_EQ(lexer_escape_value('n'), '\n');
    EXPECT_EQ(lexer_escape_value('r'), '\r');
    EXPECT_EQ(lexer_escape_value('t'), '\t');
}

TEST(EscapeValue, RejectsEverythingElse)
{
    // "Žádné další escape sekvence nejsou součástí IFJ26" (Spec §1.1, p.2).
    // '0' matters in particular: with no \0 escape a decoded value can never
    // contain NUL, which is what makes a plain char* enough for attr.str.
    for (int c : {'a', '0', 'x', 'u', 'N', 'T', 'R', '\'', ' ', '\n', '/'})
    {
        EXPECT_EQ(lexer_escape_value(c), EOF)
            << "input " << static_cast<char>(c);
    }
    // A backslash at the very end of the input lands here.
    EXPECT_EQ(lexer_escape_value(EOF), EOF);
}

// --- literals ------------------------------------------------------------

class ScanStringTest : public ::testing::Test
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

    // attr.str is owned by the caller, so every successful case frees it - that
    // is what makes Valgrind the real proof of criterion 5. The comparison goes
    // through std::string rather than STREQ so that a stray NUL inside the
    // value would show up as a length mismatch instead of silently truncating.
    void ExpectString(const std::string& input, const std::string& value)
    {
        Open(input);
        token_t token{};

        lexer_scan_string(&lex, &token);
        ASSERT_EQ(lex.error, LEXER_NO_ERROR) << input;
        EXPECT_EQ(token.type, TOKEN_STRING_LIT) << input;
        ASSERT_NE(token.attr.str, nullptr) << input;
        EXPECT_EQ(std::string(token.attr.str), value) << input;
        EXPECT_EQ(lex.pos, 0u) << input; // committed

        free(token.attr.str);
    }

    // Nothing is allocated before the scan succeeds, so no error path has
    // anything to free - there is deliberately no cleanup here.
    void ExpectLexError(const std::string& input)
    {
        Open(input);
        token_t token{};

        lexer_scan_string(&lex, &token);
        EXPECT_EQ(lex.error, LEXER_LEX_ERROR) << input;
    }
};

TEST_F(ScanStringTest, ScansAPlainLiteral)
{
    ExpectString(R"S("abc")S", "abc");
    ExpectString(R"S("a b c")S", "a b c");
    ExpectString(R"S("0123")S", "0123");
}

TEST_F(ScanStringTest, ScansAnEmptyLiteral)
{
    // Two quotes followed by anything other than a third are an empty
    // single-line literal, not the start of a """ one.
    ExpectString(R"S("")S", "");
    ExpectString(R"S("" )S", "");
}

TEST_F(ScanStringTest, DecodesEscapeSequences)
{
    ExpectString(R"S("a\nb")S", "a\nb");
    ExpectString(R"S("a\rb")S", "a\rb");
    ExpectString(R"S("a\tb")S", "a\tb");
    ExpectString(R"S("a\\b")S", "a\\b");
    ExpectString(R"S("a\"b")S", "a\"b");
    ExpectString(R"S("\n\r\t\\\"")S", "\n\r\t\\\"");
}

// An escaped quote must not close the literal.
TEST_F(ScanStringTest, DoesNotCloseOnAnEscapedQuote)
{
    ExpectString(R"S("a\"b\"c")S", "a\"b\"c");
    ExpectString(R"S("\"")S", "\"");
}

// A backslash escaping a backslash leaves the following quote free to close.
TEST_F(ScanStringTest, TreatsAnEscapedBackslashAsOneCharacter)
{
    ExpectString(R"S("a\\")S", "a\\");
    ExpectString(R"S("\\\"")S", "\\\"");
}

// --- multiline literals --------------------------------------------------

TEST_F(ScanStringTest, ScansAPlainMultilineLiteral)
{
    ExpectString(R"S("""abc""")S", "abc");
    ExpectString(R"S("""""")S", "");
}

TEST_F(ScanStringTest, KeepsLineEndsAndIndentationVerbatim)
{
    ExpectString("\"\"\"A\nB\"\"\"", "A\nB");
    ExpectString("\"\"\"\n\"\"\"", "\n");
    ExpectString("\"\"\"  a\n  b\n\"\"\"", "  a\n  b\n");
}

// "escape sekvence se v něm nevyhodnocují" (Spec §1.1, p.3) - the backslash is
// an ordinary character, and a sequence that would be illegal in "..." is fine.
TEST_F(ScanStringTest, DoesNotDecodeEscapeSequencesInAMultilineLiteral)
{
    ExpectString(R"S("""a\nb""")S", "a\\nb");
    ExpectString(R"S("""a\\b""")S", "a\\\\b");
    ExpectString(R"S("""a\xb""")S", "a\\xb");
    ExpectString(R"S("""a\""")S", "a\\");
}

TEST_F(ScanStringTest, KeepsQuotesThatAreNotATripleDelimiter)
{
    ExpectString(R"S("""a""b""")S", "a\"\"b");
    ExpectString(R"S("""a"b""")S", "a\"b");
}

// The acceptance test of this issue: the example printed in Spec §1.1, p.3.
// It exercises indentation, embedded line ends and an undecoded \n at once.
TEST_F(ScanStringTest, MatchesTheExampleFromTheSpecification)
{
    const std::string input = "\"\"\"A\n"
                              "  hoj s\\nvete\n"
                              "   \"\"\"";

    ExpectString(input, "A\n  hoj s\\nvete\n   ");
}

// Decision 4 in #22: Scala's "as many quotes as possible" closing rule is not
// reproduced - the literal ends at the first """ and the extra quote is left
// in the input for the next caller.
TEST_F(ScanStringTest, ClosesAtTheFirstTripleQuote)
{
    Open(R"S("""a"""")S");
    token_t token{};

    lexer_scan_string(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_EQ(std::string(token.attr.str), "a");
    free(token.attr.str);

    EXPECT_EQ(lexer_read_char(&lex), '"');
    EXPECT_EQ(lexer_read_char(&lex), EOF);
}

// --- reader interaction --------------------------------------------------

// Unlike an identifier or a number, a string literal has no terminator to
// un-consume: the closing delimiter belongs to the lexeme. A reflexive
// lexer_rewind at the end of the scanner would show up here.
TEST_F(ScanStringTest, ConsumesTheClosingDelimiter)
{
    Open(R"S("abc")S");
    token_t token{};

    lexer_scan_string(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    free(token.attr.str);
    EXPECT_EQ(lexer_read_char(&lex), EOF);
    EXPECT_EQ(lex.error, LEXER_NO_ERROR);

    Open(R"S("""abc""")S");
    lexer_scan_string(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    free(token.attr.str);
    EXPECT_EQ(lexer_read_char(&lex), EOF);
}

TEST_F(ScanStringTest, LeavesTheFollowingInputUntouched)
{
    Open(R"S("abc" + x)S");
    token_t token{};

    lexer_scan_string(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_EQ(std::string(token.attr.str), "abc");
    free(token.attr.str);

    std::string rest;
    for (int c; (c = lexer_read_char(&lex)) != EOF;)
    {
        rest.push_back(static_cast<char>(c));
    }
    EXPECT_EQ(rest, " + x");
    EXPECT_EQ(lex.error, LEXER_NO_ERROR);
}

TEST_F(ScanStringTest, ReportsThePositionOfTheOpeningQuote)
{
    Open("  \n  \"abc\"");

    // Stand in for the driver: consume and commit the leading whitespace.
    for (int i = 0; i < 5; i++)
    {
        ASSERT_NE(lexer_read_char(&lex), EOF);
    }
    lexer_commit(&lex);
    ASSERT_EQ(lex.line, 2);
    ASSERT_EQ(lex.col, 3);

    token_t token{};
    lexer_scan_string(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_EQ(token.line, 2);
    EXPECT_EQ(token.col, 3);
    free(token.attr.str);
}

// lexer_commit walks the lexeme counting line ends, so a multiline literal
// moves line/col on its own - the scanner must not touch them.
TEST_F(ScanStringTest, AdvancesTheLineCounterAcrossAMultilineLiteral)
{
    Open("\"\"\"A\nB\nC\"\"\"");
    token_t token{};

    lexer_scan_string(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_EQ(std::string(token.attr.str), "A\nB\nC");
    free(token.attr.str);

    EXPECT_EQ(token.line, 1); // the token starts at the opening quote
    EXPECT_EQ(token.col, 1);
    EXPECT_EQ(lex.line, 3); // two line ends inside the literal
    EXPECT_EQ(lex.col, 5);  // past 'C"""'
}

// --- malformed literals -> error 1 --------------------------------------

TEST_F(ScanStringTest, RejectsAnUnterminatedSingleLineLiteral)
{
    for (const char* input : {R"S(")S", R"S("abc)S", R"S("a\)S", R"S("a\\)S"})
    {
        ExpectLexError(input);
    }
}

// "nesmí obsahovat skutečný znak konce řádku" (Spec §1.1, p.2)
TEST_F(ScanStringTest, RejectsARealLineEndInsideASingleLineLiteral)
{
    ExpectLexError("\"abc\ndef\"");
    ExpectLexError("\"abc\n");
    ExpectLexError("\"\n\"");
}

TEST_F(ScanStringTest, RejectsAnUnknownEscapeSequence)
{
    for (const char* input :
         {R"S("a\xb")S", R"S("\0")S", R"S("\'")S", R"S("\N")S", R"S("\T")S",
          R"S("a\ b")S", R"S("\/")S"})
    {
        ExpectLexError(input);
    }
}

TEST_F(ScanStringTest, RejectsAnUnterminatedMultilineLiteral)
{
    // Three to five quotes are all openers with nothing to close them.
    for (const char* input :
         {R"S(""")S", R"S("""")S", R"S(""""")S", R"S("""abc)S", R"S("""abc")S",
          R"S("""abc"")S", "\"\"\"abc\n"})
    {
        ExpectLexError(input);
    }
}

// --- buffer growth -------------------------------------------------------

TEST_F(ScanStringTest, ScansALiteralLongerThanTheInitialBuffer)
{
    const std::string body(1500, 'x');
    ExpectString("\"\"\"" + body + "\"\"\"", body);
}

// Decoding shrinks the value, so the single malloc(length + 1) upper bound has
// to hold across a realloc that moved the reader buffer mid-lexeme.
TEST_F(ScanStringTest, DecodesEscapesAcrossABufferGrowth)
{
    std::string input = "\"";
    std::string expected;
    for (int i = 0; i < 600; i++)
    {
        input += "\\n";
        expected += "\n";
    }
    input += "\"";

    ExpectString(input, expected);
}

} // namespace
