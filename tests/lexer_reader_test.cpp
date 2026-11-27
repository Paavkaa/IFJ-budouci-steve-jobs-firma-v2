// Tests for the character reader (#100, part 3).
// Rewind, peek and lexeme commit get their own tests once they exist.
#include <gtest/gtest.h>

#include <string>

// The reader is internal, so the tests build their own instance instead of
// going through lexer_init, which drives the module's private one.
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

class ReaderTest : public ::testing::Test
{
  protected:
    // Zero-initialised on purpose: lexer_state_init decides whether to allocate
    // by testing buf against NULL, so an indeterminate struct would be read.
    lexer_t lex{};
    FILE* stream = nullptr;

    void Open(const std::string& text)
    {
        stream = StreamOf(text);
        lexer_state_init(&lex, stream);
    }

    void TearDown() override
    {
        lexer_state_cleanup(&lex);
        if (stream != nullptr)
        {
            fclose(stream);
        }
    }
};

TEST_F(ReaderTest, InitAllocatesABufferAndReportsNoError)
{
    Open("a");
    EXPECT_NE(lex.buf, nullptr);
    EXPECT_GT(lex.cap, 0u);
    EXPECT_EQ(lex.error, LEXER_NO_ERROR);
}

TEST_F(ReaderTest, ReturnsCharactersInOrderThenEof)
{
    Open("ab");
    EXPECT_EQ(lexer_read_char(&lex), 'a');
    EXPECT_EQ(lexer_read_char(&lex), 'b');
    EXPECT_EQ(lexer_read_char(&lex), EOF);
}

TEST_F(ReaderTest, EofIsReturnedRepeatedly)
{
    Open("a");
    lexer_read_char(&lex);
    EXPECT_EQ(lexer_read_char(&lex), EOF);
    EXPECT_EQ(lexer_read_char(&lex), EOF);
}

TEST_F(ReaderTest, EmptyInputIsEofImmediately)
{
    Open("");
    EXPECT_EQ(lexer_read_char(&lex), EOF);
}

TEST_F(ReaderTest, PlainEndOfInputIsNotAnError)
{
    Open("a");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    EXPECT_EQ(lex.error, LEXER_NO_ERROR);
}

// The invariant: line and col describe buf[0], so reading must not move them.
TEST_F(ReaderTest, PositionDoesNotMoveWhileReading)
{
    Open("a\nb");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    EXPECT_EQ(lex.line, 1);
    EXPECT_EQ(lex.col, 1);
}

TEST_F(ReaderTest, ConsumedCharactersStayInTheBuffer)
{
    Open("abc");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    EXPECT_EQ(lex.len, 2u);
    EXPECT_EQ(lex.pos, 2u);
}

// EOF must stay distinguishable from a real byte, so it is never buffered.
TEST_F(ReaderTest, EofDoesNotGrowTheBuffer)
{
    Open("a");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    EXPECT_EQ(lex.len, 1u);
    EXPECT_EQ(lex.pos, 1u);
}

// 0xFF sign-extends to -1 when it travels through a signed char, which is
// exactly the value of EOF.
TEST_F(ReaderTest, ByteAbove127IsNotMistakenForEof)
{
    Open(std::string("\xFF", 1));
    EXPECT_EQ(lexer_read_char(&lex), 255);
}

TEST_F(ReaderTest, RewindServesTheSameCharactersAgain)
{
    Open("abc");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_rewind(&lex, 2);
    EXPECT_EQ(lexer_read_char(&lex), 'b');
    EXPECT_EQ(lexer_read_char(&lex), 'c');
}

// The characters stay buffered - that is what lets them be served again.
TEST_F(ReaderTest, RewindMovesPosButNotLen)
{
    Open("abc");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_rewind(&lex, 2);
    EXPECT_EQ(lex.pos, 1u);
    EXPECT_EQ(lex.len, 3u);
}

TEST_F(ReaderTest, RewindingNothingChangesNothing)
{
    Open("ab");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_rewind(&lex, 0);
    EXPECT_EQ(lex.pos, 2u);
}

// The invariant again: only committing a lexeme may move line and col.
TEST_F(ReaderTest, RewindDoesNotMovePosition)
{
    Open("a\nb");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_rewind(&lex, 2);
    EXPECT_EQ(lex.line, 1);
    EXPECT_EQ(lex.col, 1);
}

// Only a rewind reaches the buffered branch of lexer_read_char, where a
// signed char would turn 0xFF into -1 and make it look like EOF.
TEST_F(ReaderTest, RewoundHighByteIsStillNotEof)
{
    Open(std::string("\xFF", 1));
    EXPECT_EQ(lexer_read_char(&lex), 255);
    lexer_rewind(&lex, 1);
    EXPECT_EQ(lexer_read_char(&lex), 255);
}

TEST_F(ReaderTest, RewindsAccumulate)
{
    Open("abc");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_rewind(&lex, 1);
    lexer_rewind(&lex, 1);
    EXPECT_EQ(lexer_read_char(&lex), 'b');
}

TEST_F(ReaderTest, PeekReturnsTheNextCharacterWithoutConsumingIt)
{
    Open("abc");
    EXPECT_EQ(lexer_peek_char(&lex, 1), 'a');
    EXPECT_EQ(lex.pos, 0u);
}

TEST_F(ReaderTest, PeekReachesFurtherThanOneCharacter)
{
    Open("abc");
    EXPECT_EQ(lexer_peek_char(&lex, 3), 'c');
    EXPECT_EQ(lex.pos, 0u);
}

TEST_F(ReaderTest, ReadAfterPeekStartsWhereThePeekBegan)
{
    Open("abc");
    EXPECT_EQ(lexer_peek_char(&lex, 1), 'a');
    EXPECT_EQ(lexer_read_char(&lex), 'a');
}

// Guards the rewind amount: rewinding by n instead of by what was actually
// consumed would underflow here, because EOF never moves pos.
TEST_F(ReaderTest, PeekPastTheEndReturnsEofAndConsumesNothing)
{
    Open("a");
    EXPECT_EQ(lexer_peek_char(&lex, 3), EOF);
    EXPECT_EQ(lex.pos, 0u);
}

TEST_F(ReaderTest, PeekOnEmptyInputReturnsEof)
{
    Open("");
    EXPECT_EQ(lexer_peek_char(&lex, 1), EOF);
}

TEST_F(ReaderTest, PeekDoesNotMovePosition)
{
    Open("a\nb");
    lexer_peek_char(&lex, 3);
    EXPECT_EQ(lex.line, 1);
    EXPECT_EQ(lex.col, 1);
}

TEST_F(ReaderTest, LexemeViewCoversTheConsumedCharacters)
{
    Open("abc");
    lexer_read_char(&lex);
    lexer_read_char(&lex);

    size_t length = 0;
    const char* text = lexer_lexeme(&lex, &length);
    ASSERT_EQ(length, 2u);
    EXPECT_EQ(std::string(text, length), "ab");
}

TEST_F(ReaderTest, LexemeIsEmptyAfterACommit)
{
    Open("abc");
    lexer_read_char(&lex);
    lexer_commit(&lex);

    size_t length = 0;
    lexer_lexeme(&lex, &length);
    EXPECT_EQ(length, 0u);
}

// Commit is the only place that moves line and col - once, over the whole
// lexeme, which is why a two-character lexeme must advance col by two.
TEST_F(ReaderTest, CommitAdvancesTheColumnOverTheWholeLexeme)
{
    Open("abc");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_commit(&lex);
    EXPECT_EQ(lex.line, 1);
    EXPECT_EQ(lex.col, 3);
}

TEST_F(ReaderTest, CommitCountsLineFeeds)
{
    Open("a\nb");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_commit(&lex);
    EXPECT_EQ(lex.line, 2);
    EXPECT_EQ(lex.col, 1);
}

TEST_F(ReaderTest, CommitResetsPos)
{
    Open("abc");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_commit(&lex);
    EXPECT_EQ(lex.pos, 0u);
}

// The whole reason len and pos are two different numbers: characters read
// ahead but not consumed belong to the next lexeme and must survive.
TEST_F(ReaderTest, LookaheadSurvivesACommit)
{
    Open("abc");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_peek_char(&lex, 1);
    lexer_commit(&lex);
    EXPECT_EQ(lex.len, 1u);
    EXPECT_EQ(lexer_read_char(&lex), 'c');
}

TEST_F(ReaderTest, PositionAccumulatesAcrossCommits)
{
    Open("ab\ncd");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_commit(&lex);
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_commit(&lex);
    EXPECT_EQ(lex.line, 2);
    EXPECT_EQ(lex.col, 3);
}

TEST_F(ReaderTest, CommittingAnEmptyLexemeChangesNothing)
{
    Open("abc");
    lexer_commit(&lex);
    EXPECT_EQ(lex.line, 1);
    EXPECT_EQ(lex.col, 1);
    EXPECT_EQ(lex.pos, 0u);
    EXPECT_EQ(lex.len, 0u);
}

// A lexeme longer than the initial buffer is the only way to reach realloc.
// A multiline string literal is the realistic case.
TEST_F(ReaderTest, BufferGrowsBeyondItsInitialCapacity)
{
    const std::string text(3000, 'x');
    Open(text);
    const size_t initial = lex.cap;

    for (size_t i = 0; i < text.size(); i++)
    {
        ASSERT_EQ(lexer_read_char(&lex), 'x') << "at offset " << i;
    }

    EXPECT_EQ(lexer_read_char(&lex), EOF);
    EXPECT_GT(lex.cap, initial);
    EXPECT_EQ(lex.len, text.size());
}

// realloc may move the block, so the characters read before the growth have
// to still be there afterwards.
TEST_F(ReaderTest, ContentSurvivesTheBufferGrowth)
{
    std::string text(2000, 'a');
    text.front() = 'f';
    text.back() = 'z';
    Open(text);

    for (size_t i = 0; i < text.size(); i++)
    {
        lexer_read_char(&lex);
    }

    lexer_rewind(&lex, 1);
    EXPECT_EQ(lexer_read_char(&lex), 'z');
    lexer_rewind(&lex, text.size());
    EXPECT_EQ(lexer_read_char(&lex), 'f');
}

// getc returns EOF for a broken stream too, so the two cases are told apart
// by the error flag - this is the half that plain end of input never reaches.
TEST(ReaderErrorTest, ReadFailureIsNotMistakenForEndOfInput)
{
    lexer_t lex{};
    FILE* writeOnly = fopen("/dev/null", "w");
    ASSERT_NE(writeOnly, nullptr);

    lexer_state_init(&lex, writeOnly);
    EXPECT_EQ(lexer_read_char(&lex), EOF);
    EXPECT_EQ(lex.error, LEXER_READ_ERROR);

    lexer_state_cleanup(&lex);
    fclose(writeOnly);
}

// The public entry points drive one private instance. The contract says they
// may be repeated and that cleanup leaves the stream open.
TEST(PublicApiTest, CleanupLeavesTheStreamOpen)
{
    FILE* stream = StreamOf("ab");
    lexer_init(stream);
    lexer_cleanup();

    EXPECT_EQ(getc(stream), 'a');
    fclose(stream);
}

TEST(PublicApiTest, InitAndCleanupCanBeRepeated)
{
    FILE* first = StreamOf("a");
    FILE* second = StreamOf("b");

    lexer_init(first);
    lexer_init(second);
    lexer_cleanup();
    lexer_cleanup();

    EXPECT_EQ(getc(second), 'b');
    fclose(first);
    fclose(second);
}

} // namespace
