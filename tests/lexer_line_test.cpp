// Logical line ends and LF inside brackets (#25).
//
// A LF is a logical line end only outside brackets; inside them it is plain
// whitespace (Spec 1.2, p.3). Lines that hold no token at all - blank, blanks
// only, or comment only - are ignored and produce nothing. These rules are
// only observable in the token stream, so the tests go through the public API.
#include <gtest/gtest.h>

#include <cstdlib>
#include <string>
#include <vector>

extern "C" {
#include "../src/lexer.h"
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

    class LogicalLineTest : public ::testing::Test
    {
    protected:
        FILE* stream = nullptr;

        // The private instance outlives a single test, so it has to be reset here.
        void TearDown() override
        {
            lexer_cleanup();
            if (stream != nullptr)
            {
                fclose(stream);
                stream = nullptr;
            }
        }

        std::vector<token_type_t> Lex(const std::string& input)
        {
            stream = StreamOf(input);
            lexer_init(stream);

            std::vector<token_type_t> types;
            for (int i = 0; i < 64; i++)
            {
                token_t token = lexer_next_token();
                types.push_back(token.type);
                if (token.type == TOKEN_ID || token.type == TOKEN_STRING_LIT)
                {
                    free(token.attr.str);
                }
                if (token.type == TOKEN_EOF)
                {
                    break;
                }
            }
            return types;
        }

        int CountNewlines(const std::string& input)
        {
            int count = 0;
            for (token_type_t type : Lex(input))
            {
                if (type == TOKEN_NEWLINE)
                {
                    count++;
                }
            }
            return count;
        }
    };

    // --- a LF outside brackets ends the logical line -------------------------

    TEST_F(LogicalLineTest, LineFeedBetweenTokensEndsTheLine)
    {
        EXPECT_EQ(Lex("a\nb"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_NEWLINE, TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    TEST_F(LogicalLineTest, NewlineCarriesThePositionOfTheLineItEnds)
    {
        stream = StreamOf("a\nb");
        lexer_init(stream);

        free(lexer_next_token().attr.str);
        token_t newline = lexer_next_token();

        ASSERT_EQ(newline.type, TOKEN_NEWLINE);
        EXPECT_EQ(newline.line, 1);
        EXPECT_EQ(newline.col, 2);
    }

    // Spec 1.2, p.4: no separator is needed before end of file.
    TEST_F(LogicalLineTest, InputEndingWithoutALineFeedStillEndsTheLine)
    {
        EXPECT_EQ(Lex("a"), (std::vector<token_type_t>{TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    TEST_F(LogicalLineTest, TrailingLineFeedAfterTheLastTokenStillEndsTheLine)
    {
        EXPECT_EQ(Lex("a\n"),
                  (std::vector<token_type_t>{TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    // --- lines that hold no token are ignored --------------------------------

    TEST_F(LogicalLineTest, BlankLinesProduceNothing)
    {
        EXPECT_EQ(CountNewlines("a\n\n\nb"), 2);
    }

    TEST_F(LogicalLineTest, LeadingBlankLinesProduceNothing)
    {
        EXPECT_EQ(Lex("\n\n\na"), (std::vector<token_type_t>{TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    TEST_F(LogicalLineTest, WhitespaceOnlyLinesProduceNothing)
    {
        EXPECT_EQ(Lex("   \n\t\na"),
                  (std::vector<token_type_t>{TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    // Spec 1.2, p.3 lists comment-only lines next to blank ones: both ignored.
    TEST_F(LogicalLineTest, CommentOnlyLineProducesNothing)
    {
        EXPECT_EQ(Lex("// note\na"),
                  (std::vector<token_type_t>{TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    TEST_F(LogicalLineTest, BlockCommentOnlyLineProducesNothing)
    {
        EXPECT_EQ(Lex("/* note\n   more */\na"),
                  (std::vector<token_type_t>{TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    // A comment after a real token still closes that line.
    TEST_F(LogicalLineTest, CommentAfterATokenStillEndsTheLine)
    {
        EXPECT_EQ(Lex("a // note\nb"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_NEWLINE, TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    // --- a LF inside brackets is whitespace ----------------------------------

    TEST_F(LogicalLineTest, LineFeedInsideBracketsIsNotALineEnd)
    {
        EXPECT_EQ(Lex("a(1,\n  2)"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_LPAR, TOKEN_INT_LIT, TOKEN_COMMA,
                      TOKEN_INT_LIT, TOKEN_RPAR, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    TEST_F(LogicalLineTest, NestedBracketsAreCounted)
    {
        EXPECT_EQ(CountNewlines("a((\n  1\n  ))"), 1);
    }

    TEST_F(LogicalLineTest, TheLineEndsAgainOnceTheBracketsClose)
    {
        EXPECT_EQ(CountNewlines("a(\n  1)\nb"), 2);
    }

    // --- semicolons separate statements inside one logical line --------------

    TEST_F(LogicalLineTest, SemicolonDoesNotEndTheLogicalLine)
    {
        EXPECT_EQ(Lex("a; b"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_SEMICOLON, TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    TEST_F(LogicalLineTest, SemicolonsAndLineEndsCombine)
    {
        EXPECT_EQ(CountNewlines("a; b\nc; d"), 2);
    }

    // --- continuation lines inside brackets ----------------------------------
    //
    // Spec 1.2, p.3: inside brackets the next physical line has to be indented
    // strictly deeper than the start of the logical line. Counting brackets is
    // not enough - the baseline is where the logical line began.

    TEST_F(LogicalLineTest, ContinuationIndentedDeeperIsAccepted)
    {
        EXPECT_EQ(Lex("a(1,\n  2)"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_LPAR, TOKEN_INT_LIT, TOKEN_COMMA,
                      TOKEN_INT_LIT, TOKEN_RPAR, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    // A failure surfaces as TOKEN_EOF, so the stream is cut short.
    TEST_F(LogicalLineTest, ContinuationAtTheSameIndentIsRejected)
    {
        EXPECT_EQ(Lex("a(1,\n2)"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_LPAR, TOKEN_INT_LIT, TOKEN_COMMA,
                      TOKEN_EOF}));
    }

    // The indented first line opens a block, hence the leading INDENT (#26).
    TEST_F(LogicalLineTest, ContinuationShallowerThanTheLineStartIsRejected)
    {
        EXPECT_EQ(Lex("  a(1,\n 2)"),
                  (std::vector<token_type_t>{
                      TOKEN_INDENT, TOKEN_ID, TOKEN_LPAR, TOKEN_INT_LIT,
                      TOKEN_COMMA, TOKEN_EOF}));
    }

    // The baseline is the logical line, not column zero.
    TEST_F(LogicalLineTest, ContinuationIsMeasuredAgainstTheLogicalLineStart)
    {
        EXPECT_EQ(Lex("    a(1,\n      2)"),
                  (std::vector<token_type_t>{
                      TOKEN_INDENT, TOKEN_ID, TOKEN_LPAR, TOKEN_INT_LIT,
                      TOKEN_COMMA, TOKEN_INT_LIT, TOKEN_RPAR, TOKEN_NEWLINE, TOKEN_DEDENT,
                      TOKEN_EOF}));
    }

    // The baseline is a count of spaces, not the column of the first token, so
    // a comment in front of it must not raise the bar for the continuation.
    TEST_F(LogicalLineTest, CommentBeforeTheLineStartDoesNotRaiseTheBaseline)
    {
        EXPECT_EQ(Lex("x\n  /* c */ a(1,\n    2)"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_NEWLINE, TOKEN_INDENT, TOKEN_ID,
                      TOKEN_LPAR, TOKEN_INT_LIT, TOKEN_COMMA, TOKEN_INT_LIT,
                      TOKEN_RPAR, TOKEN_NEWLINE, TOKEN_DEDENT, TOKEN_EOF}));
    }

    TEST_F(LogicalLineTest, BaselineBehindACommentStillRejectsAFlatContinuation)
    {
        EXPECT_EQ(Lex("x\n  /* c */ a(1,\n  2)"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_NEWLINE, TOKEN_INDENT, TOKEN_ID,
                      TOKEN_LPAR, TOKEN_INT_LIT, TOKEN_COMMA, TOKEN_EOF}));
    }

    // Blank lines are ignored everywhere, so there is nothing to indent.
    TEST_F(LogicalLineTest, BlankContinuationLineIsNotChecked)
    {
        EXPECT_EQ(Lex("a(1,\n\n  2)"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_LPAR, TOKEN_INT_LIT, TOKEN_COMMA,
                      TOKEN_INT_LIT, TOKEN_RPAR, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    // --- a logical line left open at EOF (#144) ------------------------------
    //
    // A program need not end with a line break, but the grammar ends every
    // logical line with one. The lexer therefore synthesizes the missing
    // NEWLINE at EOF - before the closing DEDENTs, and never twice.

    TEST_F(LogicalLineTest, InlineFunctionBodyWithoutTrailingLineFeed)
    {
        EXPECT_EQ(Lex("def f() : Int =\n    return 1"),
                  (std::vector<token_type_t>{
                      TOKEN_DEF, TOKEN_ID, TOKEN_LPAR, TOKEN_RPAR, TOKEN_COLON,
                      TOKEN_INT, TOKEN_ASSIGN, TOKEN_NEWLINE, TOKEN_INDENT,
                      TOKEN_RETURN, TOKEN_INT_LIT, TOKEN_NEWLINE,
                      TOKEN_DEDENT, TOKEN_EOF}));
    }

    TEST_F(LogicalLineTest, BareReturnWithoutTrailingLineFeed)
    {
        EXPECT_EQ(Lex("def f() : Unit =\n    return"),
                  (std::vector<token_type_t>{
                      TOKEN_DEF, TOKEN_ID, TOKEN_LPAR, TOKEN_RPAR, TOKEN_COLON,
                      TOKEN_UNIT, TOKEN_ASSIGN, TOKEN_NEWLINE, TOKEN_INDENT,
                      TOKEN_RETURN, TOKEN_NEWLINE, TOKEN_DEDENT, TOKEN_EOF}));
    }

    // The synthesized newline precedes every pending DEDENT, not just the first.
    TEST_F(LogicalLineTest, SeveralPendingDedentsFollowTheSynthesizedNewline)
    {
        EXPECT_EQ(Lex("def f() : Int =\n    if a then\n        return 1"),
                  (std::vector<token_type_t>{
                      TOKEN_DEF, TOKEN_ID, TOKEN_LPAR, TOKEN_RPAR, TOKEN_COLON,
                      TOKEN_INT, TOKEN_ASSIGN, TOKEN_NEWLINE, TOKEN_INDENT,
                      TOKEN_IF, TOKEN_ID, TOKEN_THEN, TOKEN_NEWLINE,
                      TOKEN_INDENT, TOKEN_RETURN, TOKEN_INT_LIT,
                      TOKEN_NEWLINE, TOKEN_DEDENT, TOKEN_DEDENT, TOKEN_EOF}));
    }

    // A comment is not a token, so the line it trails still owes its newline
    // and a comment-only last line owes nothing.
    TEST_F(LogicalLineTest, LineCommentAtEndOfInputGetsOneNewline)
    {
        EXPECT_EQ(CountNewlines("val a = 1 // note"), 1);
        EXPECT_EQ(CountNewlines("val a = 1\n// note"), 1);
    }

    TEST_F(LogicalLineTest, PrologOnlyFileWithoutTrailingLineFeed)
    {
        EXPECT_EQ(Lex("import ifj26"),
                  (std::vector<token_type_t>{
                      TOKEN_IMPORT, TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    // Nothing is owed when no token opened a line, so these stay empty.
    TEST_F(LogicalLineTest, EmptyInputSynthesizesNoNewline)
    {
        EXPECT_EQ(Lex(""), (std::vector<token_type_t>{TOKEN_EOF}));
        EXPECT_EQ(Lex("\n"), (std::vector<token_type_t>{TOKEN_EOF}));
        EXPECT_EQ(Lex("   \n"), (std::vector<token_type_t>{TOKEN_EOF}));
    }

    // An existing final newline must not be doubled, however many blank lines
    // or comments follow it.
    TEST_F(LogicalLineTest, TrailingLineFeedIsNeverDoubled)
    {
        EXPECT_EQ(CountNewlines("val a = 1\n"), 1);
        EXPECT_EQ(CountNewlines("val a = 1\n\n\n"), 1);
        EXPECT_EQ(CountNewlines("val a = 1\n// note\n"), 1);
    }

    // Inside brackets a line end is whitespace, so an unclosed bracket at EOF
    // owes no newline - the parser reports the unfinished expression instead.
    TEST_F(LogicalLineTest, UnclosedBracketAtEndOfInputOwesNoNewline)
    {
        EXPECT_EQ(Lex("a(1,\n   2"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_LPAR, TOKEN_INT_LIT, TOKEN_COMMA,
                      TOKEN_INT_LIT, TOKEN_EOF}));
    }

    // A lexical failure cuts the stream short; it does not gain a newline.
    TEST_F(LogicalLineTest, LexicalErrorAtEndOfInputOwesNoNewline)
    {
        EXPECT_EQ(Lex("val a = #"),
                  (std::vector<token_type_t>{
                      TOKEN_VAL, TOKEN_ID, TOKEN_ASSIGN, TOKEN_EOF}));
        EXPECT_EQ(lexer_status().code, 1);
    }
}
