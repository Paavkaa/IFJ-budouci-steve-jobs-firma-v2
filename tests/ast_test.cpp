// Tests for AST node allocation defaults.
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #57, "Emit arithmetic operators with type materialization"
 */
#include <gtest/gtest.h>

extern "C"
{
#include "../src/ast.h"
}

namespace
{

class AstTest : public ::testing::Test
{
  protected:
    void TearDown() override
    {
        ast_release_all();
    }
};

TEST_F(AstTest, NewNodeHasNoResolvedTypeYet)
{
    // Zero would read as TY_INT, so ast_new has to set TY_UNKNOWN explicitly.
    Node* node = ast_new(N_BIN_OP, 3, 7);
    ASSERT_NE(node, nullptr);
    EXPECT_EQ(node->type, TY_UNKNOWN);
    EXPECT_EQ(node->kind, N_BIN_OP);
    EXPECT_EQ(node->pos.line, 3);
    EXPECT_EQ(node->pos.col, 7);
    EXPECT_EQ(node->next, nullptr);
}

TEST_F(AstTest, TypeCanBeResolvedLater)
{
    Node* node = ast_new(N_IDENT, 1, 1);
    ASSERT_NE(node, nullptr);
    node->type = TY_DOUBLE;
    EXPECT_EQ(node->type, TY_DOUBLE);
}

} // namespace
