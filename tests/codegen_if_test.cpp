// Tests for if statements (#55).
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #55, "Emit labels and jumps for if"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class IfTest : public CodegenTest
{
  protected:
    static Node* If(Node* cond, Node* then_body, Node* else_body = nullptr)
    {
        Node* stmt = New(N_IF_STMT);
        stmt->if_stmt.cond = cond;
        stmt->if_stmt.then_body = then_body;
        stmt->if_stmt.else_body = else_body;
        return stmt;
    }

    static Lines MainBody(const Output& out)
    {
        long push = out.Find("LABEL $run");
        EXPECT_GE(push, 0);
        if (push < 0)
        {
            return {};
        }
        return Lines(out.lines.begin() + push + 1, out.lines.end());
    }
};

TEST_F(IfTest, IfWithElse)
{
    // var x = 1; if x < 5 then x = 2 else x = 3
    Output out = Generate(Program({Main(
        "run", Block({Var("x", Int(1)), If(Bin(TOKEN_LT, Ident("x"), Int(5)),
                                           Block({Assign("x", Int(2))}),
                                           Block({Assign("x", Int(3))}))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(MainBody(out),
              (Lines{"PUSHFRAME", "DEFVAR LF@x$1", "MOVE LF@x$1 int@1",
                     "PUSHS LF@x$1", "PUSHS int@5", "LTS", "PUSHS bool@false",
                     "JUMPIFEQS %if1_else", "MOVE LF@x$1 int@2",
                     "JUMP %if1_end", "LABEL %if1_else", "MOVE LF@x$1 int@3",
                     "LABEL %if1_end", "POPFRAME", "RETURN"}));
}

TEST_F(IfTest, IfWithoutElseJumpsToTheEnd)
{
    // BOOLTHEN makes else optional.
    Output out = Generate(Program({Main(
        "run", Block({Var("x", Int(1)), If(Bin(TOKEN_EQ, Ident("x"), Int(1)),
                                           Block({Assign("x", Int(2))}))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(MainBody(out),
              (Lines{"PUSHFRAME", "DEFVAR LF@x$1", "MOVE LF@x$1 int@1",
                     "PUSHS LF@x$1", "PUSHS int@1", "EQS", "PUSHS bool@false",
                     "JUMPIFEQS %if1_end", "MOVE LF@x$1 int@2",
                     "LABEL %if1_end", "POPFRAME", "RETURN"}));
}

TEST_F(IfTest, ConditionIsEvaluatedExactlyOnce)
{
    Output out = Generate(
        Program({Func("check", TY_BOOL, Bool(true)),
                 Main("run", Block({If(Bin(TOKEN_EQ, Call("check"), Bool(true)),
                                       Block({ExprStmt(Int(1))}),
                                       Block({ExprStmt(Int(2))}))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.Count("CALL $check"), 1u);
}

TEST_F(IfTest, NestedIfsGetDistinctLabels)
{
    // if a then (if b then .. else ..) else (if c then ..)
    Node* inner_then = If(Bin(TOKEN_LT, Int(1), Int(2)),
                          Block({ExprStmt(Int(1))}), Block({ExprStmt(Int(2))}));
    Node* inner_else =
        If(Bin(TOKEN_LT, Int(3), Int(4)), Block({ExprStmt(Int(3))}));
    Output out = Generate(Program(
        {Main("run", Block({If(Bin(TOKEN_LT, Int(0), Int(1)),
                               Block({inner_then}), Block({inner_else}))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    // Outer is 1, the nested ones 2 and 3, in source order.
    EXPECT_EQ(MainBody(out), (Lines{"PUSHFRAME",
                                    "PUSHS int@0",
                                    "PUSHS int@1",
                                    "LTS",
                                    "PUSHS bool@false",
                                    "JUMPIFEQS %if1_else",
                                    "PUSHS int@1",
                                    "PUSHS int@2",
                                    "LTS",
                                    "PUSHS bool@false",
                                    "JUMPIFEQS %if2_else",
                                    "JUMP %if2_end",
                                    "LABEL %if2_else",
                                    "LABEL %if2_end",
                                    "JUMP %if1_end",
                                    "LABEL %if1_else",
                                    "PUSHS int@3",
                                    "PUSHS int@4",
                                    "LTS",
                                    "PUSHS bool@false",
                                    "JUMPIFEQS %if3_end",
                                    "LABEL %if3_end",
                                    "LABEL %if1_end",
                                    "POPFRAME",
                                    "RETURN"}));
}

TEST_F(IfTest, LabelsAreUniqueAcrossFunctions)
{
    Node* cond_f = Bin(TOKEN_LT, Int(1), Int(2));
    Node* cond_g = Bin(TOKEN_LT, Int(1), Int(2));
    Output out = Generate(Program(
        {Func("f", TY_UNIT, Block({If(cond_f, Block({ExprStmt(Int(1))}))})),
         Func("g", TY_UNIT, Block({If(cond_g, Block({ExprStmt(Int(1))}))})),
         Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.Count("LABEL %if1_end"), 1u);
    EXPECT_EQ(out.Count("LABEL %if2_end"), 1u);
    for (const std::string& line : out.lines)
    {
        if (line.rfind("LABEL", 0) == 0)
        {
            EXPECT_EQ(out.Count(line), 1u) << line;
        }
    }
}

TEST_F(IfTest, BranchesAreSeparateScopesWithHoistedLocals)
{
    // if .. then { var y = 1 } else { var y = 2 }; var z = 3
    Output out = Generate(Program({Main(
        "run", Block({If(Bin(TOKEN_LT, Int(1), Int(2)),
                         Block({Var("y", Int(1))}), Block({Var("y", Int(2))})),
                      Var("z", Int(3))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    Lines body = MainBody(out);
    ASSERT_GE(body.size(), 4u);
    EXPECT_EQ(Lines(body.begin(), body.begin() + 4),
              (Lines{"PUSHFRAME", "DEFVAR LF@y$1", "DEFVAR LF@y$2",
                     "DEFVAR LF@z$3"}));
    EXPECT_GE(out.Find("MOVE LF@y$1 int@1"), 0);
    EXPECT_GE(out.Find("MOVE LF@y$2 int@2"), 0);
    EXPECT_GE(out.Find("MOVE LF@z$3 int@3"), 0);
}

TEST_F(IfTest, NestedIfLocalsAreNumberedInVisitOrder)
{
    // The numbering of declare_locals and gen_stmt has to agree.
    Node* inner = If(Bin(TOKEN_LT, Int(1), Int(2)), Block({Var("a", Int(1))}),
                     Block({Var("b", Ident("x"))}));
    Output out = Generate(Program(
        {Main("run", Block({Var("x", Int(0)),
                            If(Bin(TOKEN_LT, Int(1), Int(2)), Block({inner}),
                               Block({Var("c", Ident("x"))}))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_GE(out.Find("DEFVAR LF@a$2"), 0);
    EXPECT_GE(out.Find("DEFVAR LF@b$3"), 0);
    EXPECT_GE(out.Find("DEFVAR LF@c$4"), 0);
    EXPECT_GE(out.Find("MOVE LF@a$2 int@1"), 0);
    EXPECT_GE(out.Find("MOVE LF@b$3 LF@x$1"), 0);
    EXPECT_GE(out.Find("MOVE LF@c$4 LF@x$1"), 0);
}

TEST_F(IfTest, ReturnInBothBranches)
{
    // def sign(n: Int): Int = if n < 0 then return 0 else return 1
    Node* ret_then = New(N_RETURN_STMT);
    ret_then->return_stmt.value = Int(0);
    Node* ret_else = New(N_RETURN_STMT);
    ret_else->return_stmt.value = Int(1);
    Output out = Generate(
        Program({Func("sign", TY_INT,
                      Block({If(Bin(TOKEN_LT, Ident("n"), Int(0)),
                                Block({ret_then}), Block({ret_else}))}),
                      {{Param("n", TY_INT)}}),
                 Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long jump = out.Find("JUMPIFEQS %if1_else");
    ASSERT_GE(jump, 0);
    EXPECT_EQ(
        Lines(out.lines.begin() + jump + 1, out.lines.begin() + jump + 10),
        (Lines{"PUSHS int@0", "POPFRAME", "RETURN", "JUMP %if1_end",
               "LABEL %if1_else", "PUSHS int@1", "POPFRAME", "RETURN",
               "LABEL %if1_end"}));
}

TEST_F(IfTest, OneLineBranchBodies)
{
    // CONTROL: if c then f() else x = 2  (bodies without an indented block)
    Output out = Generate(Program(
        {Func("f", TY_UNIT, Block({})),
         Main("run",
              Block({Var("x", Int(1)), If(Bin(TOKEN_LT, Int(1), Int(2)),
                                          Call("f"), Assign("x", Int(2)))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long jump = out.Find("JUMPIFEQS %if1_else");
    ASSERT_GE(jump, 0);
    EXPECT_EQ(
        Lines(out.lines.begin() + jump + 1, out.lines.begin() + jump + 7),
        (Lines{"CREATEFRAME", "CALL $f", "JUMP %if1_end", "LABEL %if1_else",
               "MOVE LF@x$1 int@2", "LABEL %if1_end"}));
}

TEST_F(IfTest, BareExpressionAtTheEndOfABodyIsTheResult)
{
    // A body whose last node is an expression without an N_EXPR_STMT wrapper
    Output out = Generate(
        Program({Func("f", TY_INT, Block({Var("a", Int(4)), Ident("a")})),
                 Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long label = out.Find("LABEL $f");
    ASSERT_GE(label, 0);
    EXPECT_EQ(out.lines[label + 4], "PUSHS LF@a$1");
}

TEST_F(IfTest, FailingConditionIsAnInternalError)
{
    Output out = Generate(Program(
        {Main("run", Block({If(Ident("nope"), Block({ExprStmt(Int(1))}))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(IfTest, FailingBranchIsAnInternalError)
{
    Output then_fails = Generate(Program({Main(
        "run", Block({If(Bool(true), Block({Assign("nope", Int(1))}))}))}));
    EXPECT_EQ(then_fails.rc, CODEGEN_ERR_INTERNAL);
    Output else_fails = Generate(
        Program({Main("run", Block({If(Bool(true), Block({ExprStmt(Int(1))}),
                                       Block({Assign("nope", Int(1))}))}))}));
    EXPECT_EQ(else_fails.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
