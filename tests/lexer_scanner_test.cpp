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

// --- keyword lookup ------------------------------------------------------
// A pure function over (pointer, length) - no lexer instance involved.

bool Lookup(const char* word, token_type_t* type)
{
    return lexer_keyword_lookup(word, strlen(word), type);
}

// The keyword tokens are a contiguous run in token_type_t.
constexpr int kKeywordCount = TOKEN_TYPE - TOKEN_DEF + 1;

// Spec §1.1, p.2 - base keywords first, then the ones reserved by extensions.
const char* const kKeywords[] = {
    "def", "do",     "Double",  "else", "if",    "import",
    "Int", "return", "String",  "then", "Unit",  "val",
    "var", "while",  "Boolean", "case", "class", "extension",
    "for", "List",   "match",   "type",
};

TEST(KeywordLookup, EveryKeywordMapsToAKeywordToken)
{
    for (const char* word : kKeywords)
    {
        token_type_t got{};
        ASSERT_TRUE(Lookup(word, &got)) << word;
        EXPECT_GE(static_cast<int>(got), static_cast<int>(TOKEN_DEF)) << word;
        EXPECT_LE(static_cast<int>(got), static_cast<int>(TOKEN_TYPE)) << word;
    }
}

// Catches the table drifting from the enum: a keyword token with no lexeme, or
// two lexemes mapped onto the same token by a copy-paste slip.
TEST(KeywordLookup, CoversEveryKeywordTokenExactlyOnce)
{
    ASSERT_EQ(static_cast<int>(sizeof kKeywords / sizeof kKeywords[0]),
              kKeywordCount);

    int seen[kKeywordCount] = {};
    for (const char* word : kKeywords)
    {
        token_type_t got{};
        ASSERT_TRUE(Lookup(word, &got)) << word;
        seen[got - TOKEN_DEF]++;
    }
    for (int i = 0; i < kKeywordCount; i++)
    {
        EXPECT_EQ(seen[i], 1) << "token " << static_cast<int>(TOKEN_DEF) + i;
    }
}

TEST(KeywordLookup, IsCaseSensitiveAndNotPrefixBased)
{
    // "int"/"INT"/"IF" differ only in case (Spec §1.1, p.2 - case-sensitive).
    // "Integer"/"vall" extend a keyword; "main" belongs to @main (#23).
    for (const char* word :
         {"int", "INT", "IF", "Integer", "vall", "ifx", "main", "x"})
    {
        token_type_t got{};
        EXPECT_FALSE(Lookup(word, &got)) << word;
    }
}

// BOOLTHEN literals (Spec 5.2, p.10) come from the same lookup, outside the
// keyword run of the enum (#145).
TEST(KeywordLookup, BooleanLiteralsMapToLiteralTokens)
{
    token_type_t got{};
    ASSERT_TRUE(Lookup("true", &got));
    EXPECT_EQ(got, TOKEN_TRUE_LIT);

    ASSERT_TRUE(Lookup("false", &got));
    EXPECT_EQ(got, TOKEN_FALSE_LIT);
}

TEST(KeywordLookup, BooleanLiteralsAreCaseSensitiveAndNotPrefixBased)
{
    for (const char* word :
         {"True", "False", "TRUE", "trueValue", "false_", "tru", "falsey"})
    {
        token_type_t got{};
        EXPECT_FALSE(Lookup(word, &got)) << word;
    }
}

// The real caller passes a pointer into lexer->buf, which is not
// NUL-terminated - the length argument is the only thing that bounds it.
TEST(KeywordLookup, UsesTheGivenLengthAndNotNulTermination)
{
    token_type_t got{};
    ASSERT_TRUE(lexer_keyword_lookup("ifx", 2, &got));
    EXPECT_EQ(got, TOKEN_IF);

    ASSERT_TRUE(lexer_keyword_lookup("valued", 3, &got));
    EXPECT_EQ(got, TOKEN_VAL);

    EXPECT_FALSE(lexer_keyword_lookup("while", 4, &got));
}

class ScanIdentifierTest : public ::testing::Test
{
  protected:
    // Zero-initialised on purpose: lexer_state_init decides whether to allocate
    // by testing buf against NULL, so an indeterminate struct would be read.
    lexer_t lex{};
    FILE* stream = nullptr;

    // Re-openable: lexer_state_init keeps the buffer and resets the position,
    // which is exactly the contract in lexer.h ("may be called repeatedly").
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

TEST_F(ScanIdentifierTest, ScansAPlainIdentifier)
{
    Open("abc ");
    token_t token{};

    lexer_scan_identifier(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_EQ(token.type, TOKEN_ID);
    ASSERT_NE(token.attr.str, nullptr);
    EXPECT_STREQ(token.attr.str, "abc");
    EXPECT_EQ(lex.pos, 0u); // the lexeme was committed
    free(token.attr.str);
}

TEST_F(ScanIdentifierTest, StopsAtTheFirstCharacterThatIsNotIdentifierPart)
{
    Open("a1_b(");
    token_t token{};

    lexer_scan_identifier(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_STREQ(token.attr.str, "a1_b");
    free(token.attr.str);

    EXPECT_EQ(lexer_peek_char(&lex, 1), '(');
}

// The terminating character must be un-consumed, not swallowed - otherwise the
// driver loses a token after every identifier.
TEST_F(ScanIdentifierTest, LeavesTheFollowingInputUntouched)
{
    Open("a1_b 42");
    token_t token{};

    lexer_scan_identifier(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_STREQ(token.attr.str, "a1_b");
    free(token.attr.str);

    std::string rest;
    for (int c; (c = lexer_read_char(&lex)) != EOF;)
    {
        rest.push_back(static_cast<char>(c));
    }
    EXPECT_EQ(rest, " 42");
    EXPECT_EQ(lex.error, LEXER_NO_ERROR);
}

// EOF is returned without advancing the position, so the scanner must not
// rewind on that path - the mirror image of the test above.
TEST_F(ScanIdentifierTest, ScansAnIdentifierEndingAtEndOfInput)
{
    Open("abc");
    token_t token{};

    lexer_scan_identifier(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_STREQ(token.attr.str, "abc");
    free(token.attr.str);

    EXPECT_EQ(lexer_read_char(&lex), EOF);
    EXPECT_EQ(lex.error, LEXER_NO_ERROR);
}

TEST_F(ScanIdentifierTest, AcceptsUnderscoreFollowedByIdentifierCharacters)
{
    for (const char* name : {"_foo", "__", "_1", "_x9_"})
    {
        Open(std::string(name) + " ");
        token_t token{};

        lexer_scan_identifier(&lex, &token);
        ASSERT_EQ(lex.error, LEXER_NO_ERROR) << name;
        EXPECT_EQ(token.type, TOKEN_ID) << name;
        ASSERT_NE(token.attr.str, nullptr) << name;
        EXPECT_STREQ(token.attr.str, name);
        free(token.attr.str);
    }
}

// Spec §1.1, p.2: "Samotné podtržítko není identifikátor." It is still a
// valid lexeme, so using it is up to the parser (error 2, #187).
/*
 * AI refactor:
 *   prompt: issue #187, "Lex a lone underscore as a token so its use is a
 *   syntax error"
 */
TEST_F(ScanIdentifierTest, ABareUnderscoreIsATokenOfItsOwn)
{
    for (const char* input : {"_", "_ x", "_)", "_\n"})
    {
        Open(input);
        token_t token{};

        lexer_scan_identifier(&lex, &token);
        EXPECT_EQ(lex.error, LEXER_NO_ERROR) << input;
        EXPECT_EQ(token.type, TOKEN_UNDERSCORE) << input;
        EXPECT_EQ(token.attr.str, nullptr) << input;
        EXPECT_EQ(token.line, 1) << input;
        EXPECT_EQ(token.col, 1) << input;
    }
}

// Criterion: a token of its own per keyword, and no attribute to free.
TEST_F(ScanIdentifierTest, ReturnsAKeywordTokenWithoutAnAttribute)
{
    const struct
    {
        const char* input;
        token_type_t type;
    } cases[] = {
        {"while ", TOKEN_WHILE}, {"def ", TOKEN_DEF},   {"Int ", TOKEN_INT},
        {"val ", TOKEN_VAL},     {"then ", TOKEN_THEN},
    };
    for (const auto& c : cases)
    {
        Open(c.input);
        token_t token{};

        lexer_scan_identifier(&lex, &token);
        ASSERT_EQ(lex.error, LEXER_NO_ERROR) << c.input;
        EXPECT_EQ(token.type, c.type) << c.input;
        EXPECT_EQ(token.attr.str, nullptr) << c.input; // deliberately not freed
    }
}

TEST_F(ScanIdentifierTest, DoesNotTreatCaseVariantsOrPrefixesAsKeywords)
{
    for (const char* name :
         {"int", "INT", "Integer", "vall", "IF", "main", "While"})
    {
        Open(std::string(name) + " ");
        token_t token{};

        lexer_scan_identifier(&lex, &token);
        ASSERT_EQ(lex.error, LEXER_NO_ERROR) << name;
        EXPECT_EQ(token.type, TOKEN_ID) << name;
        EXPECT_STREQ(token.attr.str, name);
        free(token.attr.str);
    }
}

// The token carries the position of its first character, not the position the
// reader ends up at - lexer_commit moves line/col past the lexeme.
TEST_F(ScanIdentifierTest, ReportsThePositionOfTheFirstCharacter)
{
    Open("  \n  abc");

    // Stand in for the driver: consume and commit the leading whitespace.
    for (int i = 0; i < 5; i++)
    {
        ASSERT_NE(lexer_read_char(&lex), EOF);
    }
    lexer_commit(&lex);
    ASSERT_EQ(lex.line, 2);
    ASSERT_EQ(lex.col, 3);

    token_t token{};
    lexer_scan_identifier(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_EQ(token.line, 2);
    EXPECT_EQ(token.col, 3);
    EXPECT_STREQ(token.attr.str, "abc");
    free(token.attr.str);
}

// Forces the buffer to grow mid-lexeme: realloc moves buf, so a lexeme pointer
// taken before the last read would dangle.
TEST_F(ScanIdentifierTest, ScansAnIdentifierLongerThanTheInitialBuffer)
{
    const std::string name(2000, 'x');
    Open(name + " ");
    token_t token{};

    lexer_scan_identifier(&lex, &token);
    ASSERT_EQ(lex.error, LEXER_NO_ERROR);
    EXPECT_EQ(token.type, TOKEN_ID);
    ASSERT_NE(token.attr.str, nullptr);
    EXPECT_EQ(std::string(token.attr.str), name);
    free(token.attr.str);
}

} // namespace