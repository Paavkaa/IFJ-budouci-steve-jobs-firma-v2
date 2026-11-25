// Token-level lexing: input -> token sequence (#28, exercises #108's dispatch).
// Unlike the scanner tests this one goes through the public API - the dispatch
// runs on the lexer's private instance, unreachable from the test.
//
// Error cases go through lexer_status(): through the public API a rejected
// character is just TOKEN_EOF, the exit code is the only observable difference.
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

    class NextTokenTest : public ::testing::Test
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

        // Drains to TOKEN_EOF. The cap keeps a dispatch bug a failure, not a hang.
        std::vector<token_type_t> Lex(const std::string& input)
        {
            stream = StreamOf(input);
            lexer_init(stream);

            std::vector<token_type_t> types;
            for (int i = 0; i < 64; i++)
            {
                token_t token = lexer_next_token();
                types.push_back(token.type);
                // "lexer allocates / parser frees" - here the test is the parser.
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
    };

    // --- end of input --------------------------------------------------------

    TEST_F(NextTokenTest, EmptyInputYieldsEof)
    {
        EXPECT_EQ(Lex(""), std::vector<token_type_t>{TOKEN_EOF});
    }

    TEST_F(NextTokenTest, BlanksOnlyYieldEof)
    {
        EXPECT_EQ(Lex("  \t\n  "), std::vector<token_type_t>{TOKEN_EOF});
    }

    // --- dispatch ------------------------------------------------------------

    TEST_F(NextTokenTest, Declaration)
    {
        EXPECT_EQ(Lex("val x = 1 + 2"),
                  (std::vector<token_type_t>{
                      TOKEN_VAL, TOKEN_ID, TOKEN_ASSIGN,
                      TOKEN_INT_LIT, TOKEN_PLUS,
                      TOKEN_INT_LIT, TOKEN_NEWLINE, TOKEN_EOF
                  }));
    }

    // A lone '_' is a token of its own, '_x' and '__' are identifiers (#187)
    TEST_F(NextTokenTest, LoneUnderscoreIsNotAnIdentifier)
    {
        EXPECT_EQ(Lex("val _ = _x + __"),
                  (std::vector<token_type_t>{
                      TOKEN_VAL, TOKEN_UNDERSCORE, TOKEN_ASSIGN,
                      TOKEN_ID, TOKEN_PLUS, TOKEN_ID,
                      TOKEN_NEWLINE, TOKEN_EOF
                  }));
    }

    TEST_F(NextTokenTest, StringAndExponent)
    {
        EXPECT_EQ(Lex("\"ahoj\" 1.5e2"),
                  (std::vector<token_type_t>{
                      TOKEN_STRING_LIT, TOKEN_DOUBLE_LIT,
                      TOKEN_NEWLINE, TOKEN_EOF
                  }));
    }

    // Members on number literals: only a digit makes the dot a fraction (#194)
    TEST_F(NextTokenTest, MembersOnNumberLiterals)
    {
        EXPECT_EQ(Lex("3.toString 1.5.floor .5.toInt"),
                  (std::vector<token_type_t>{
                      TOKEN_INT_LIT, TOKEN_DOT, TOKEN_ID,
                      TOKEN_DOUBLE_LIT, TOKEN_DOT, TOKEN_ID,
                      TOKEN_DOUBLE_LIT, TOKEN_DOT, TOKEN_ID,
                      TOKEN_NEWLINE, TOKEN_EOF
                  }));
    }

    // A leading '.' reaches the number scanner only when a digit follows it.
    TEST_F(NextTokenTest, LeadingDotNeedsADigit)
    {
        EXPECT_EQ(Lex(".5 ."), (std::vector<token_type_t>{
                      TOKEN_DOUBLE_LIT,
                      TOKEN_DOT, TOKEN_NEWLINE, TOKEN_EOF
                  }));
    }

    // --- Boolean literals (BOOLTHEN, Spec 5.2, p.10, #145) -------------------

    TEST_F(NextTokenTest, BooleanLiteralInAnInitializer)
    {
        EXPECT_EQ(Lex("val t: Boolean = true"),
                  (std::vector<token_type_t>{
                      TOKEN_VAL, TOKEN_ID, TOKEN_COLON, TOKEN_BOOLEAN,
                      TOKEN_ASSIGN, TOKEN_TRUE_LIT, TOKEN_NEWLINE, TOKEN_EOF
                  }));
    }

    TEST_F(NextTokenTest, BooleanLiteralInACondition)
    {
        EXPECT_EQ(Lex("if x == false then"),
                  (std::vector<token_type_t>{
                      TOKEN_IF, TOKEN_ID, TOKEN_EQ, TOKEN_FALSE_LIT,
                      TOKEN_THEN, TOKEN_NEWLINE, TOKEN_EOF
                  }));
    }

    TEST_F(NextTokenTest, BooleanLiteralsAsArguments)
    {
        EXPECT_EQ(Lex("f(true, false)"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_LPAR, TOKEN_TRUE_LIT, TOKEN_COMMA,
                      TOKEN_FALSE_LIT, TOKEN_RPAR, TOKEN_NEWLINE, TOKEN_EOF
                  }));
    }

    // '!' and '&&' right next to the literal must still split off
    TEST_F(NextTokenTest, BooleanLiteralsWithBooleanOperators)
    {
        EXPECT_EQ(Lex("!true&&false || x"),
                  (std::vector<token_type_t>{
                      TOKEN_NOT, TOKEN_TRUE_LIT, TOKEN_AND, TOKEN_FALSE_LIT,
                      TOKEN_OR, TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF
                  }));
    }

    TEST_F(NextTokenTest, BooleanLiteralLookalikesAreIdentifiers)
    {
        EXPECT_EQ(Lex("trueValue false_ True False"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_ID, TOKEN_ID, TOKEN_ID,
                      TOKEN_NEWLINE, TOKEN_EOF
                  }));
    }

    // A literal carries no payload, so the parser must not free one; the
    // identifier next to it keeps its own copy of the name.
    TEST_F(NextTokenTest, BooleanLiteralHasNoPayload)
    {
        stream = StreamOf("true trueValue");
        lexer_init(stream);

        token_t literal = lexer_next_token();
        EXPECT_EQ(literal.type, TOKEN_TRUE_LIT);
        EXPECT_EQ(literal.attr.str, nullptr);
        EXPECT_EQ(literal.line, 1);
        EXPECT_EQ(literal.col, 1);

        token_t id = lexer_next_token();
        ASSERT_EQ(id.type, TOKEN_ID);
        ASSERT_NE(id.attr.str, nullptr);
        EXPECT_STREQ(id.attr.str, "trueValue");
        EXPECT_EQ(id.col, 6);
        free(id.attr.str);
    }

    // --- comments vs. division ----------------------------------------------

    TEST_F(NextTokenTest, SlashIsDivision)
    {
        EXPECT_EQ(Lex("a / b // c"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_DIV, TOKEN_ID,
                      TOKEN_NEWLINE, TOKEN_EOF
                  }));
    }

    TEST_F(NextTokenTest, BlockCommentSeparatesTokens)
    {
        EXPECT_EQ(Lex("a /* c */ b"),
                  (std::vector<token_type_t>{TOKEN_ID, TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    // Regression: a line comment leaves its LF in the stream, so the skip layer
    // has to loop back to the blanks - one call of each is not enough.
    TEST_F(NextTokenTest, ConsecutiveLineComments)
    {
        EXPECT_EQ(Lex("// a\n// b\nx"),
                  (std::vector<token_type_t>{TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    // --- status (#27) --------------------------------------------------------
    // Lex() drains to TOKEN_EOF, so the status it leaves behind is the final one.

    TEST_F(NextTokenTest, ValidInputReportsNoError)
    {
        Lex("val x = 1\nval y = 2\n");
        EXPECT_EQ(lexer_status().code, 0);
    }

    // An unknown character has no scanner of its own, so it falls through to the
    // operator scanner, which rejects it - Spec §6, s.18: that is exit code 1.
    TEST_F(NextTokenTest, UnknownCharacterIsExitCode1)
    {
        Lex("a # b");
        const lexer_status_t status = lexer_status();
        EXPECT_EQ(status.code, 1);
        EXPECT_EQ(status.line, 1);
        EXPECT_EQ(status.col, 3);
    }

    TEST_F(NextTokenTest, PositionPointsAtTheOffendingLexeme)
    {
        Lex("a\nb\n  # x");
        const lexer_status_t status = lexer_status();
        EXPECT_EQ(status.line, 3);
        EXPECT_EQ(status.col, 3);
    }

    // main's drain loop keeps calling after the error, so the error has to be
    // sticky: no further token, and the reported position must not drift.
    TEST_F(NextTokenTest, ErrorIsSticky)
    {
        Lex("a # b");
        const lexer_status_t first = lexer_status();

        EXPECT_EQ(lexer_next_token().type, TOKEN_EOF);
        const lexer_status_t second = lexer_status();

        EXPECT_EQ(second.code, first.code);
        EXPECT_EQ(second.line, first.line);
        EXPECT_EQ(second.col, first.col);
    }

    TEST_F(NextTokenTest, UnterminatedBlockCommentIsExitCode1)
    {
        Lex("/* a");
        EXPECT_EQ(lexer_status().code, 1);
    }

    // Spec §1.1, s.3: a block comment containing an LF ends the line, so no
    // token may follow it on that line - a lexical error, not a parse error.
    TEST_F(NextTokenTest, TokenAfterMultilineBlockCommentIsExitCode1)
    {
        Lex("/* a\nb */ x");
        const lexer_status_t status = lexer_status();
        EXPECT_EQ(status.code, 1);
        EXPECT_EQ(status.line, 2);
        EXPECT_EQ(status.col, 6);
    }
} // namespace
