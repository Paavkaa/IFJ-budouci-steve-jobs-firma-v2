// Indentation blocks (#26).
//
// IFJ26 has no braces - blocks are delimited by indentation alone (Spec 1.2,
// p.3). The lexer keeps a stack of indentation levels and turns changes in it
// into TOKEN_INDENT and TOKEN_DEDENT, which is what the grammar uses in place
// of brackets. One logical line can open at most one block but may close
// several, so DEDENT is the only one of the two that needs a queue.
#include <gtest/gtest.h>

#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>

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

    class IndentTest : public ::testing::Test
    {
    protected:
        FILE* stream = nullptr;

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

        int Count(const std::string& input, token_type_t wanted)
        {
            int count = 0;
            for (token_type_t type : Lex(input))
            {
                if (type == wanted)
                {
                    count++;
                }
            }
            return count;
        }
    };

    // --- opening a block -----------------------------------------------------

    TEST_F(IndentTest, DeeperLineOpensABlock)
    {
        EXPECT_EQ(Lex("a\n  b"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_NEWLINE, TOKEN_INDENT, TOKEN_ID,
                      TOKEN_NEWLINE, TOKEN_DEDENT, TOKEN_EOF}));
    }

    TEST_F(IndentTest, SameIndentDoesNotOpenAnything)
    {
        EXPECT_EQ(Count("a\nb\nc", TOKEN_INDENT), 0);
    }

    // One line can only ever open one level, however deep it jumps.
    TEST_F(IndentTest, ADeepJumpIsStillOneIndent)
    {
        EXPECT_EQ(Count("a\n        b", TOKEN_INDENT), 1);
    }

    // --- closing a block -----------------------------------------------------

    TEST_F(IndentTest, ShallowerLineClosesABlock)
    {
        EXPECT_EQ(Lex("a\n  b\nc"),
                  (std::vector<token_type_t>{
                      TOKEN_ID, TOKEN_NEWLINE, TOKEN_INDENT, TOKEN_ID,
                      TOKEN_NEWLINE, TOKEN_DEDENT, TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    // Unlike INDENT, one line may close several levels at once.
    TEST_F(IndentTest, SeveralLevelsCloseAtOnce)
    {
        EXPECT_EQ(Count("a\n  b\n    c\nd", TOKEN_DEDENT), 2);
    }

    TEST_F(IndentTest, LevelsOpenAndCloseInPairs)
    {
        const std::string input = "a\n  b\n    c\nd";
        EXPECT_EQ(Count(input, TOKEN_INDENT), Count(input, TOKEN_DEDENT));
    }

    // --- end of file ---------------------------------------------------------

    // The file may end with blocks still open; without flushing them the parser
    // would never see them close and would reject valid input.
    TEST_F(IndentTest, OpenBlocksAreClosedAtEndOfFile)
    {
        EXPECT_EQ(Count("a\n  b", TOKEN_DEDENT), 1);
    }

    TEST_F(IndentTest, EveryOpenLevelIsClosedAtEndOfFile)
    {
        EXPECT_EQ(Count("a\n  b\n    c", TOKEN_DEDENT), 2);
    }

    TEST_F(IndentTest, DedentsComeBeforeEndOfFile)
    {
        std::vector<token_type_t> types = Lex("a\n  b");
        ASSERT_GE(types.size(), 2u);
        EXPECT_EQ(types.back(), TOKEN_EOF);
        EXPECT_EQ(types[types.size() - 2], TOKEN_DEDENT);
    }

    TEST_F(IndentTest, NothingToCloseAtTopLevel)
    {
        EXPECT_EQ(Count("a\nb", TOKEN_DEDENT), 0);
    }

    // --- lines that hold no token leave the stack alone ----------------------

    TEST_F(IndentTest, BlankLineDoesNotChangeTheLevel)
    {
        EXPECT_EQ(Count("a\n  b\n\n  c", TOKEN_DEDENT), 1);
    }

    TEST_F(IndentTest, CommentOnlyLineDoesNotChangeTheLevel)
    {
        EXPECT_EQ(Count("a\n  b\n// note\n  c", TOKEN_DEDENT), 1);
    }

    // --- tabs ----------------------------------------------------------------

    // Spec 1.2, p.3: indentation is spaces only. A failure surfaces as EOF.
    TEST_F(IndentTest, TabIndentIsRejected)
    {
        EXPECT_EQ(Lex("\ta"), (std::vector<token_type_t>{TOKEN_EOF}));
    }

    TEST_F(IndentTest, TabBetweenTokensIsOrdinaryWhitespace)
    {
        EXPECT_EQ(Lex("a\tb"),
                  (std::vector<token_type_t>{TOKEN_ID, TOKEN_ID, TOKEN_NEWLINE, TOKEN_EOF}));
    }

    // --- inconsistent nesting ------------------------------------------------

    // Dedenting to a level that was never on the stack is an error: 3 is
    // neither 6 nor 0.
    TEST_F(IndentTest, DedentToAnUnknownLevelIsRejected)
    {
        std::vector<token_type_t> types = Lex("a\n      b\n   c");
        EXPECT_EQ(types.back(), TOKEN_EOF);
        EXPECT_EQ(std::count(types.begin(), types.end(), TOKEN_ID), 2);
    }

    // --- brackets ------------------------------------------------------------

    // Spec 1.2, p.3: a block cannot start inside brackets.
    TEST_F(IndentTest, NoBlockOpensInsideBrackets)
    {
        EXPECT_EQ(Count("a(\n  1)\nb", TOKEN_INDENT), 0);
    }

    TEST_F(IndentTest, IndentationResumesAfterTheBracketsClose)
    {
        EXPECT_EQ(Count("a(\n  1)\n  b", TOKEN_INDENT), 1);
    }

    // --- the else rule -------------------------------------------------------

    // Spec 2.4, p.7: else sits on its own logical line, aligned with the if.
    // The block above it therefore closes first - the grammar has to expect a
    // DEDENT between the branch and the else.
    TEST_F(IndentTest, ElseAlignedWithIfIsAccepted)
    {
        EXPECT_EQ(Lex("if x then\n  a\nelse\n  b"),
                  (std::vector<token_type_t>{
                      TOKEN_IF, TOKEN_ID, TOKEN_THEN, TOKEN_NEWLINE,
                      TOKEN_INDENT, TOKEN_ID, TOKEN_NEWLINE, TOKEN_DEDENT,
                      TOKEN_ELSE, TOKEN_NEWLINE, TOKEN_INDENT, TOKEN_ID,
                      TOKEN_NEWLINE, TOKEN_DEDENT, TOKEN_EOF}));
    }

    // --- only spaces count as indentation ------------------------------------
    //
    // Spec 1.2, p.3 measures the indentation as the number of spaces at the
    // start of the line, which is not the same as the column the first token
    // sits in: a comment behaves as whitespace and must not widen it.

    TEST_F(IndentTest, CommentBeforeTheFirstTokenDoesNotWidenTheIndent)
    {
        EXPECT_EQ(Lex("def main(): Unit =\n  /* init */ val x = 1\n  print(x)\n"),
                  (std::vector<token_type_t>{
                      TOKEN_DEF, TOKEN_ID, TOKEN_LPAR, TOKEN_RPAR, TOKEN_COLON,
                      TOKEN_UNIT, TOKEN_ASSIGN, TOKEN_NEWLINE, TOKEN_INDENT,
                      TOKEN_VAL, TOKEN_ID, TOKEN_ASSIGN, TOKEN_INT_LIT,
                      TOKEN_NEWLINE, TOKEN_ID, TOKEN_LPAR, TOKEN_ID, TOKEN_RPAR,
                      TOKEN_NEWLINE, TOKEN_DEDENT, TOKEN_EOF}));
    }

    TEST_F(IndentTest, CommentInsideABlockDoesNotOpenANestedBlock)
    {
        const std::string input =
            "def main(): Unit =\n  val x = 1\n  /* twice */ val y = x + x\n";
        EXPECT_EQ(Count(input, TOKEN_INDENT), 1);
        EXPECT_EQ(Count(input, TOKEN_DEDENT), 1);
    }

    TEST_F(IndentTest, CommentBeforeTheFirstLineDoesNotOpenABlock)
    {
        std::vector<token_type_t> types = Lex("/* prolog */ def main(): Unit =\n");
        ASSERT_FALSE(types.empty());
        EXPECT_EQ(types.front(), TOKEN_DEF);
        EXPECT_EQ(Count("/* prolog */ def main(): Unit =\n", TOKEN_INDENT), 0);
    }

    // The indent is a count of spaces, so neither a tab-free carriage return
    // nor the bytes of a non-ASCII comment may contribute to it.
    TEST_F(IndentTest, CarriageReturnIsNotIndentation)
    {
        EXPECT_EQ(Count("a\n\r b", TOKEN_INDENT), 0);
    }

    // The Spec does not limit the nesting, so 100 levels open and close like
    // two do (#196)
    /*
     * AI coworked, refactor, tested:
     *   prompt: issue #196, "Allow more than 64 levels of indentation"
     */
    TEST_F(IndentTest, DeepNestingOpensAndClosesEveryLevel)
    {
        std::string input;
        for (int level = 0; level < 100; level++)
        {
            input += std::string(2 * level, ' ') + "if a then\n";
        }
        input += std::string(200, ' ') + "b\nc\n";

        // Lex stops after 64 tokens, this input has over 500
        stream = StreamOf(input);
        lexer_init(stream);
        int indents = 0;
        int dedents = 0;
        for (int i = 0; i < 2000; i++)
        {
            token_t token = lexer_next_token();
            indents += token.type == TOKEN_INDENT;
            dedents += token.type == TOKEN_DEDENT;
            if (token.type == TOKEN_ID)
            {
                free(token.attr.str);
            }
            if (token.type == TOKEN_EOF)
            {
                break;
            }
        }
        EXPECT_EQ(indents, 100);
        EXPECT_EQ(dedents, 100);
    }

    TEST_F(IndentTest, NonAsciiCommentDoesNotWidenTheIndent)
    {
        EXPECT_EQ(Count("a\n  b\n  /* \xc5\xbelu\xc5\xa5ou\xc4\x8dk\xc3\xbd */ c\nd",
                        TOKEN_INDENT),
                  1);
    }
}
