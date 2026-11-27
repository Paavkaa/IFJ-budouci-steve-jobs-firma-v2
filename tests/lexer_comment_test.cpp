// Line comments and nested block comments (#24).
// Token-level lexing (input -> token sequence) belongs to #28.
//
// The point of this scanner is not "skip some characters" but the verdict it
// returns: a block comment is one whitespace or one line end depending on
// whether it contains a LF (Spec 1.1, p.3). Every case therefore checks the
// verdict, and most of them also check what was left in the stream - the LF is
// deliberately not consumed, because turning it into a logical line end is the
// job of #25.
#include <gtest/gtest.h>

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

class SkipCommentTest : public ::testing::Test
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

    void ExpectSkip(const std::string& input, lexer_skip_t verdict,
                    const std::string& rest)
    {
        Open(input);
        EXPECT_EQ(lexer_skip_comment(&lex), verdict) << "input: " << input;
        EXPECT_EQ(lex.error, LEXER_NO_ERROR) << "input: " << input;
        // Every scanner asserts pos == 0 on entry, so the skipper has to hand
        // the lexer back in that state.
        EXPECT_EQ(lex.pos, 0u) << "input: " << input;
        EXPECT_EQ(Drain(), rest) << "input: " << input;
    }

    void ExpectError(const std::string& input)
    {
        Open(input);
        EXPECT_EQ(lexer_skip_comment(&lex), LEXER_SKIP_ERROR)
            << "input: " << input;
        EXPECT_EQ(lex.error, LEXER_LEX_ERROR) << "input: " << input;
    }
};

TEST_F(SkipCommentTest, NoCommentIsLeftUntouched)
{
    ExpectSkip("abc", LEXER_SKIP_NONE, "abc");
}

TEST_F(SkipCommentTest, ASingleSlashIsNotAComment)
{
    ExpectSkip("/ 2", LEXER_SKIP_NONE, "/ 2");
}

TEST_F(SkipCommentTest, LineCommentCountsAsOneLineEnd)
{
    ExpectSkip("// text\nx", LEXER_SKIP_LINE_END, "\nx");
}

TEST_F(SkipCommentTest, LineCommentMayEndAtEndOfFile)
{
    ExpectSkip("// text", LEXER_SKIP_LINE_END, "");
}

TEST_F(SkipCommentTest, BlockCommentWithoutLineFeedIsWhitespace)
{
    ExpectSkip("/* a */ + b", LEXER_SKIP_SPACE, " + b");
}

TEST_F(SkipCommentTest, EmptyBlockCommentIsWhitespace)
{
    ExpectSkip("/**/x", LEXER_SKIP_SPACE, "x");
}

TEST_F(SkipCommentTest, BlockCommentWithLineFeedCountsAsOneLineEnd)
{
    ExpectSkip("/* a\nb */\nx", LEXER_SKIP_LINE_END, "\nx");
}

TEST_F(SkipCommentTest, BlockCommentsNest)
{
    ExpectSkip("/* a /* b */ c */x", LEXER_SKIP_SPACE, "x");
}

TEST_F(SkipCommentTest, NestingGoesDeeperThanTwo)
{
    ExpectSkip("/*/*/* x */*/*/y", LEXER_SKIP_SPACE, "y");
}

// A LF anywhere inside, however deep, switches the verdict.
TEST_F(SkipCommentTest, LineFeedInsideANestedCommentStillCounts)
{
    ExpectSkip("/* a /* b\nc */ d */\nx", LEXER_SKIP_LINE_END, "\nx");
}

TEST_F(SkipCommentTest, UnterminatedBlockCommentIsAnError)
{
    ExpectError("/* a");
}

// The star of the opening pair must not close the comment as well.
TEST_F(SkipCommentTest, SlashStarSlashIsStillOpen)
{
    ExpectError("/*/");
}

TEST_F(SkipCommentTest, UnterminatedNestedCommentIsAnError)
{
    ExpectError("/* /* */");
}

// The inner "/*" opens, the following "/" is ordinary, then "*/" closes the
// inner one - leaving the outer comment unterminated.
TEST_F(SkipCommentTest, InnerCommentSwallowsTheClosingPair)
{
    ExpectError("/* /*/ */");
}

// Spec 1.1, p.3: a block comment holding a LF acts as a line end, so nothing
// but whitespace may follow it on that line.
TEST_F(SkipCommentTest, TokenAfterAMultilineCommentIsAnError)
{
    ExpectError("/* a\n */ x");
}

TEST_F(SkipCommentTest, WhitespaceAfterAMultilineCommentIsAllowed)
{
    ExpectSkip("/* a\n */  \t\nx", LEXER_SKIP_LINE_END, "\nx");
}

TEST_F(SkipCommentTest, MultilineCommentMayEndAtEndOfFile)
{
    ExpectSkip("/* a\n */", LEXER_SKIP_LINE_END, "");
}

// A one-line comment imposes no such rule, so a token right after it is fine.
TEST_F(SkipCommentTest, TokenAfterASingleLineCommentIsAllowed)
{
    ExpectSkip("/* a */x", LEXER_SKIP_SPACE, "x");
}

TEST_F(SkipCommentTest, CommittedCommentMovesTheLineCounter)
{
    Open("/* a\nb\nc */\nx");
    EXPECT_EQ(lexer_skip_comment(&lex), LEXER_SKIP_LINE_END);
    EXPECT_EQ(lex.line, 3);
}

TEST_F(SkipCommentTest, CommittedCommentMovesTheColumn)
{
    Open("/* a */x");
    EXPECT_EQ(lexer_skip_comment(&lex), LEXER_SKIP_SPACE);
    EXPECT_EQ(lex.line, 1);
    EXPECT_EQ(lex.col, 8);
}

} // namespace
