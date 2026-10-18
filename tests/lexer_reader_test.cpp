// Tests for the character reader (#100, part 3).
// Rewind, peek and lexeme commit get their own tests once they exist.
#include <gtest/gtest.h>

#include <string>

// The reader is internal, so the tests build their own instance instead of
// going through lexer_init, which drives the module's private one.
extern "C" {
#include "../src/lexer_internal.h"
}

namespace {

FILE *StreamOf(const std::string &text) {
    FILE *stream = tmpfile();
    EXPECT_NE(stream, nullptr);
    fwrite(text.data(), 1, text.size(), stream);
    rewind(stream);
    return stream;
}

class ReaderTest : public ::testing::Test {
  protected:
    // Zero-initialised on purpose: lexer_state_init decides whether to allocate by
    // testing buf against NULL, so an indeterminate struct would be read.
    lexer_t lex{};
    FILE *stream = nullptr;

    void Open(const std::string &text) {
        stream = StreamOf(text);
        lexer_state_init(&lex, stream);
    }

    void TearDown() override {
        lexer_state_cleanup(&lex);
        if (stream != nullptr) {
            fclose(stream);
        }
    }
};

TEST_F(ReaderTest, InitAllocatesABufferAndReportsNoError) {
    Open("a");
    EXPECT_NE(lex.buf, nullptr);
    EXPECT_GT(lex.cap, 0u);
    EXPECT_EQ(lex.error, LEXER_NO_ERROR);
}

TEST_F(ReaderTest, ReturnsCharactersInOrderThenEof) {
    Open("ab");
    EXPECT_EQ(lexer_read_char(&lex), 'a');
    EXPECT_EQ(lexer_read_char(&lex), 'b');
    EXPECT_EQ(lexer_read_char(&lex), EOF);
}

TEST_F(ReaderTest, EofIsReturnedRepeatedly) {
    Open("a");
    lexer_read_char(&lex);
    EXPECT_EQ(lexer_read_char(&lex), EOF);
    EXPECT_EQ(lexer_read_char(&lex), EOF);
}

TEST_F(ReaderTest, EmptyInputIsEofImmediately) {
    Open("");
    EXPECT_EQ(lexer_read_char(&lex), EOF);
}

TEST_F(ReaderTest, PlainEndOfInputIsNotAnError) {
    Open("a");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    EXPECT_EQ(lex.error, LEXER_NO_ERROR);
}

// The invariant: line and col describe buf[0], so reading must not move them.
TEST_F(ReaderTest, PositionDoesNotMoveWhileReading) {
    Open("a\nb");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    EXPECT_EQ(lex.line, 1);
    EXPECT_EQ(lex.col, 1);
}

TEST_F(ReaderTest, ConsumedCharactersStayInTheBuffer) {
    Open("abc");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    EXPECT_EQ(lex.len, 2u);
    EXPECT_EQ(lex.pos, 2u);
}

// EOF must stay distinguishable from a real byte, so it is never buffered.
TEST_F(ReaderTest, EofDoesNotGrowTheBuffer) {
    Open("a");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    EXPECT_EQ(lex.len, 1u);
    EXPECT_EQ(lex.pos, 1u);
}

// 0xFF sign-extends to -1 when it travels through a signed char, which is
// exactly the value of EOF.
TEST_F(ReaderTest, ByteAbove127IsNotMistakenForEof) {
    Open(std::string("\xFF", 1));
    EXPECT_EQ(lexer_read_char(&lex), 255);
}

TEST_F(ReaderTest, RewindServesTheSameCharactersAgain) {
    Open("abc");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_rewind(&lex, 2);
    EXPECT_EQ(lexer_read_char(&lex), 'b');
    EXPECT_EQ(lexer_read_char(&lex), 'c');
}

// The characters stay buffered - that is what lets them be served again.
TEST_F(ReaderTest, RewindMovesPosButNotLen) {
    Open("abc");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_rewind(&lex, 2);
    EXPECT_EQ(lex.pos, 1u);
    EXPECT_EQ(lex.len, 3u);
}

TEST_F(ReaderTest, RewindingNothingChangesNothing) {
    Open("ab");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_rewind(&lex, 0);
    EXPECT_EQ(lex.pos, 2u);
}

// The invariant again: only committing a lexeme may move line and col.
TEST_F(ReaderTest, RewindDoesNotMovePosition) {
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
TEST_F(ReaderTest, RewoundHighByteIsStillNotEof) {
    Open(std::string("\xFF", 1));
    EXPECT_EQ(lexer_read_char(&lex), 255);
    lexer_rewind(&lex, 1);
    EXPECT_EQ(lexer_read_char(&lex), 255);
}

TEST_F(ReaderTest, RewindsAccumulate) {
    Open("abc");
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_read_char(&lex);
    lexer_rewind(&lex, 1);
    lexer_rewind(&lex, 1);
    EXPECT_EQ(lexer_read_char(&lex), 'b');
}

} // namespace
