// Contract guard for the token enum (#4).
// Token-level lexing tests (input -> token sequence) belong to #28.
#include <gtest/gtest.h>

#include "../src/lexer.h"

// Every token is a terminal of the LL grammar (#7-#12) and a column of the
// precedence table (#13-#15). Changing this number is a deliberate act that
// has to be announced, not a side effect of editing the enum.
// 54 + 4 interpolated-string tokens (INTERPOLATEDS, #146) + the lone
// underscore (#187).
static constexpr int kExpectedTokenCount = 59;

// Number of operators between TOKEN_NOT and TOKEN_OR inclusive.
static constexpr int kOperatorRunLength = 13;

TEST(TokenEnum, CountMatchesTheAgreedInventory)
{
    EXPECT_EQ(static_cast<int>(TOKEN_COUNT), kExpectedTokenCount);
}

TEST(TokenEnum, ValuesStartAtZeroSoTheSentinelIsUsableAsASize)
{
    EXPECT_EQ(static_cast<int>(TOKEN_ID), 0);
}

TEST(TokenEnum, OperatorsStayContiguous)
{
    EXPECT_EQ(static_cast<int>(TOKEN_OR) - static_cast<int>(TOKEN_NOT) + 1,
              kOperatorRunLength);
}

TEST(TokenStruct, CarriesTagAttributeAndPosition)
{
    token_t token{};
    token.type = TOKEN_INT_LIT;
    token.attr.int_val = 1000;
    token.line = 1;
    token.col = 1;

    EXPECT_EQ(token.type, TOKEN_INT_LIT);
    EXPECT_EQ(token.attr.int_val, 1000);
}
