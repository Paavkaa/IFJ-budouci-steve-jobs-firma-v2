// AST-shape tests for the LL parser: only the places where the node kind
// is the contract the semantic analyser and codegen rely on. Acceptance
// and rejection live in parser_program_test.cpp; this file checks the tree.
#include <gtest/gtest.h>

#include <cstdio>
#include <string>

extern "C"
{
#include "../src/ast.h"
#include "../src/lexer.h"
#include "../src/parser.h"
}

namespace
{

struct ParseResult
{
    int code;
    Node* root;
};

ParseResult Parse(const std::string& src)
{
    FILE* stream = tmpfile();
    EXPECT_NE(stream, nullptr);
    fwrite(src.data(), 1, src.size(), stream);
    rewind(stream);

    lexer_init(stream);
    Node* root = nullptr;
    const int code = parser_parse(&root);
    lexer_cleanup();
    fclose(stream);

    return {code, code == 0 ? root : nullptr};
}

std::string InFunc(const std::string& body)
{
    return "import ifj26.*\ndef f() =\n" + body;
}

// The first statement of the single function body in a program.
Node* FirstStatement(Node* program)
{
    if (program == nullptr || program->kind != N_PROGRAM)
    {
        return nullptr;
    }
    Node* fn = program->program.items.head;
    if (fn == nullptr || fn->kind != N_FUNC_DEF || fn->func_def.body == nullptr)
    {
        return nullptr;
    }
    return fn->func_def.body->block.stmts.head;
}

// An if node hides behind an expression statement when it yields a value.
Node* Unwrap(Node* node)
{
    return (node != nullptr && node->kind == N_EXPR_STMT) ? node->expr_stmt.expr
                                                          : node;
}

bool HasElse(Node* node)
{
    node = Unwrap(node);
    if (node == nullptr)
    {
        return false;
    }
    if (node->kind == N_IF_STMT)
    {
        return node->if_stmt.else_body != nullptr;
    }
    if (node->kind == N_IF_EXPR)
    {
        return node->if_expr.else_body != nullptr;
    }
    return false;
}

// Parses, asserts success and returns the first statement of the body.
class Body
{
  public:
    explicit Body(const std::string& body) : parsed_(Parse(InFunc(body)))
    {
        if (parsed_.code == 0)
        {
            statement_ = FirstStatement(parsed_.root);
        }
    }

    ~Body()
    {
        if (parsed_.root != nullptr)
        {
            ast_release_all();
        }
    }

    Body(const Body&) = delete;
    Body& operator=(const Body&) = delete;

    int code() const
    {
        return parsed_.code;
    }
    Node* statement() const
    {
        return statement_;
    }

  private:
    ParseResult parsed_;
    Node* statement_ = nullptr;
};

// rule 66: which if owns the dangling else
// Acceptance criterion 4 says both binding variants, and a wrong binding is
// still exit code 0, so only the tree can tell them apart.

TEST(ParserAst, DanglingElseBindsToTheInnerIfSameLine)
{
    Body body("  if 1 < 2 then if 1 < 3 then 1 else 2\n");
    ASSERT_EQ(body.code(), 0);
    Node* outer = body.statement();
    ASSERT_NE(outer, nullptr);
    EXPECT_FALSE(HasElse(outer));
    EXPECT_TRUE(HasElse(outer->if_stmt.then_body));
}

TEST(ParserAst, DanglingElseBindsToTheInnerIfAcrossANewline)
{
    Body body("  if 1 < 2 then if 1 < 3 then 1\n  else 2\n");
    ASSERT_EQ(body.code(), 0);
    Node* outer = body.statement();
    ASSERT_NE(outer, nullptr);
    EXPECT_FALSE(HasElse(outer));
    EXPECT_TRUE(HasElse(outer->if_stmt.then_body));
}

// An else belongs to the if it is aligned with, not to a later sibling.
TEST(ParserAst, ElseBindsToItsOwnIfNotTheNextSibling)
{
    Body body("  if 1 < 2 then\n    1\n  else\n    2\n"
              "  if 1 < 3 then\n    3\n");
    ASSERT_EQ(body.code(), 0);
    Node* first = body.statement();
    ASSERT_NE(first, nullptr);
    EXPECT_TRUE(HasElse(first));
    ASSERT_NE(first->next, nullptr);
    EXPECT_FALSE(HasElse(first->next));
}

// --- interpolated strings (INTERPOLATEDS, Spec 5.6, p.13, #146) ---

// The initializer of `val s = ...`, the first statement of the body
Node* Init(const Body& body)
{
    Node* stmt = body.statement();
    return (stmt != nullptr && stmt->kind == N_VAR_DEF) ? stmt->var_def.init
                                                        : nullptr;
}

TEST(ParserAst, InterpolationPartsAreTextVariablesAndExpressions)
{
    Body body("  val s = s\"a$b${c + 1} costs $$0\"\n");
    ASSERT_EQ(body.code(), 0);
    Node* interp = Init(body);
    ASSERT_NE(interp, nullptr);
    ASSERT_EQ(interp->kind, N_INTERP);
    EXPECT_EQ(interp->pos.col, 11);

    Node* part = interp->interp.parts.head;
    ASSERT_NE(part, nullptr);
    ASSERT_EQ(part->kind, N_STRING_LIT);
    EXPECT_STREQ(part->string_lit.value, "a");

    part = part->next;
    ASSERT_NE(part, nullptr);
    ASSERT_EQ(part->kind, N_IDENT);
    EXPECT_STREQ(part->ident.name, "b");

    part = part->next;
    ASSERT_NE(part, nullptr);
    ASSERT_EQ(part->kind, N_BIN_OP);
    EXPECT_EQ(part->bin_op.op, TOKEN_PLUS);

    part = part->next;
    ASSERT_NE(part, nullptr);
    ASSERT_EQ(part->kind, N_STRING_LIT);
    EXPECT_STREQ(part->string_lit.value, " costs $0");
    EXPECT_EQ(part->next, nullptr);
}

TEST(ParserAst, EmptyInterpolationHasNoParts)
{
    Body body("  val s = s\"\"\n");
    ASSERT_EQ(body.code(), 0);
    Node* interp = Init(body);
    ASSERT_NE(interp, nullptr);
    ASSERT_EQ(interp->kind, N_INTERP);
    EXPECT_EQ(interp->interp.parts.head, nullptr);
}

// A call with a string argument and a nested interpolation inside ${...}
TEST(ParserAst, InterpolationExpressionsKeepTheirOwnStructure)
{
    Body body("  val s = s\"${f(\"abc\")}${s\"$x\"}\"\n");
    ASSERT_EQ(body.code(), 0);
    Node* interp = Init(body);
    ASSERT_NE(interp, nullptr);
    ASSERT_EQ(interp->kind, N_INTERP);

    Node* call = interp->interp.parts.head;
    ASSERT_NE(call, nullptr);
    ASSERT_EQ(call->kind, N_CALL);
    EXPECT_STREQ(call->call.name, "f");

    Node* nested = call->next;
    ASSERT_NE(nested, nullptr);
    ASSERT_EQ(nested->kind, N_INTERP);
    ASSERT_NE(nested->interp.parts.head, nullptr);
    EXPECT_EQ(nested->interp.parts.head->kind, N_IDENT);
    EXPECT_EQ(nested->next, nullptr);
}

// The whole s"..." is one operand of the surrounding expression
TEST(ParserAst, InterpolationIsAnOperand)
{
    Body body("  val s = s\"a\" + \"b\"\n");
    ASSERT_EQ(body.code(), 0);
    Node* sum = Init(body);
    ASSERT_NE(sum, nullptr);
    ASSERT_EQ(sum->kind, N_BIN_OP);
    ASSERT_NE(sum->bin_op.lhs, nullptr);
    EXPECT_EQ(sum->bin_op.lhs->kind, N_INTERP);
    ASSERT_NE(sum->bin_op.rhs, nullptr);
    EXPECT_EQ(sum->bin_op.rhs->kind, N_STRING_LIT);
}

} // namespace
