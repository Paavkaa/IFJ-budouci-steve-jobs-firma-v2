// Tests for frames, local variables and function calls (#53).
/*
 * AI coworked, refactor, tested:
 *   prompt: issues #53, "Emit frames and function calls", and #62, "Emit code
 *   for readLine, readInt and readDouble"
 */
#include "codegen_test_util.h"

#include <cstdio>

using namespace cg;

namespace
{

class FramesTest : public CodegenTest
{
};

TEST_F(FramesTest, LocalLivesInTheFunctionFrame)
{
    Output out = Generate(Program({Main("run", Block({Var("x", Int(5))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long push = out.Find("PUSHFRAME");
    ASSERT_GE(push, 0);
    EXPECT_EQ(out.Find("DEFVAR LF@x$1"), push + 1);
    EXPECT_GT(out.Find("MOVE LF@x$1 int@5"), push + 1);
}

TEST_F(FramesTest, AllDefvarsComeRightAfterPushframe)
{
    // Including the one from the nested block, so a block that later sits in a
    // loop body never repeats its DEFVAR.
    Output out = Generate(Program(
        {Main("run", Block({Var("a", Int(1)), Assign("a", Int(2)),
                            Block({Var("b", Int(3))}), Var("c", Int(4))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long push = out.Find("PUSHFRAME");
    ASSERT_GE(push, 0);
    EXPECT_EQ(out.lines[push + 1], "DEFVAR LF@a$1");
    EXPECT_EQ(out.lines[push + 2], "DEFVAR LF@b$2");
    EXPECT_EQ(out.lines[push + 3], "DEFVAR LF@c$3");
    EXPECT_EQ(out.lines[push + 4], "MOVE LF@a$1 int@1");
    for (const std::string& line : out.lines)
    {
        if (line.rfind("DEFVAR", 0) == 0)
        {
            EXPECT_EQ(out.Count(line), 1u) << line;
        }
    }
}

TEST_F(FramesTest, ShadowingDefinitionGetsItsOwnVariable)
{
    // var x = 1; { var x = 2; var y = x }; var z = x
    Output out = Generate(Program(
        {Main("run", Block({Var("x", Int(1)),
                            Block({Var("x", Int(2)), Var("y", Ident("x"))}),
                            Var("z", Ident("x"))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_GE(out.Find("MOVE LF@x$2 int@2"), 0);
    EXPECT_GE(out.Find("MOVE LF@y$3 LF@x$2"), 0);
    EXPECT_GE(out.Find("MOVE LF@z$4 LF@x$1"), 0);
}

TEST_F(FramesTest, InitializerSeesTheOuterVariable)
{
    // { var x = 1; { var x = x } } - the right side is still the outer x
    Output out = Generate(Program({Main(
        "run", Block({Var("x", Int(1)), Block({Var("x", Ident("x"))})}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_GE(out.Find("MOVE LF@x$2 LF@x$1"), 0);
}

TEST_F(FramesTest, AssignmentWritesTheVisibleVariable)
{
    Output out = Generate(Program(
        {Main("run", Block({Var("x", Int(1)),
                            Block({Var("x", Int(2)), Assign("x", Int(3))}),
                            Assign("x", Int(4))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_GE(out.Find("MOVE LF@x$2 int@3"), 0);
    EXPECT_GE(out.Find("MOVE LF@x$1 int@4"), 0);
}

TEST_F(FramesTest, CallGetsAFreshTemporaryFrame)
{
    Output out = Generate(Program({Func("helper", TY_UNIT, Block({})),
                                   Main("run", Block({CallStmt("helper")}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long label = out.Find("LABEL $run");
    long call = out.Find("CALL $helper", label);
    ASSERT_GT(call, label);
    EXPECT_EQ(out.lines[call - 1], "CREATEFRAME");
}

TEST_F(FramesTest, CallAsExpressionStatement)
{
    Node* stmt = New(N_EXPR_STMT);
    stmt->expr_stmt.expr = Call("helper");
    Output out = Generate(Program(
        {Func("helper", TY_UNIT, Block({})), Main("run", Block({stmt}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_GE(out.Find("CALL $helper"), 0);
}

TEST_F(FramesTest, SingleLineBodyCanBeACall)
{
    // def wrap(): Unit = helper()
    Output out = Generate(Program({Func("helper", TY_UNIT, Block({})),
                                   Func("wrap", TY_UNIT, Call("helper")),
                                   Main("run", Block({CallStmt("wrap")}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long wrap = out.Find("LABEL $wrap");
    ASSERT_GE(wrap, 0);
    EXPECT_EQ(out.lines[wrap + 2], "CREATEFRAME");
    EXPECT_EQ(out.lines[wrap + 3], "CALL $helper");
}

TEST_F(FramesTest, MutualRecursion)
{
    // Functions may call each other before their definition (Spec 2.3, p.6).
    Output out = Generate(Program(
        {Main("run", Block({CallStmt("ping")})),
         Func("ping", TY_UNIT, Block({Var("n", Int(1)), CallStmt("pong")})),
         Func("pong", TY_UNIT, Block({Var("n", Int(2)), CallStmt("ping")}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long ping = out.Find("LABEL $ping");
    long pong = out.Find("LABEL $pong");
    ASSERT_GE(ping, 0);
    ASSERT_GE(pong, 0);
    EXPECT_GT(out.Find("CALL $pong", ping), ping);
    EXPECT_GT(out.Find("CALL $ping", pong), pong);
    // Each activation declares its local in its own, freshly pushed frame.
    EXPECT_EQ(out.lines[ping + 1], "PUSHFRAME");
    EXPECT_EQ(out.lines[ping + 2], "DEFVAR LF@n$1");
    EXPECT_EQ(out.lines[pong + 1], "PUSHFRAME");
    EXPECT_EQ(out.lines[pong + 2], "DEFVAR LF@n$1");
}

TEST_F(FramesTest, ConstantsUseTheTargetNotation)
{
    Output out = Generate(Program(
        {Main("run", Block({Var("i", Int(1000000)), Var("d", Double(1.5)),
                            Var("t", Bool(true)), Var("f", Bool(false)),
                            Var("s", String("a b#c\\d\n\"x\t"))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    char expected_double[64];
    snprintf(expected_double, sizeof expected_double, "MOVE LF@d$2 float@%a",
             1.5);
    EXPECT_GE(out.Find("MOVE LF@i$1 int@1000000"), 0);
    EXPECT_GE(out.Find(expected_double), 0);
    EXPECT_GE(out.Find("MOVE LF@t$3 bool@true"), 0);
    EXPECT_GE(out.Find("MOVE LF@f$4 bool@false"), 0);
    EXPECT_GE(out.Find("MOVE LF@s$5 string@a\\032b\\035c\\092d\\010\"x\\009"),
              0);
}

TEST_F(FramesTest, EmptyStringIsJustThePrefix)
{
    Output out =
        Generate(Program({Main("run", Block({Var("s", String(""))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_GE(out.Find("MOVE LF@s$1 string@"), 0);
}

TEST_F(FramesTest, TermExpressionStatementProducesNoCode)
{
    Node* stmt = New(N_EXPR_STMT);
    stmt->expr_stmt.expr = Int(7);
    Output out = Generate(Program({Main("run", Block({stmt}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long push = out.Find("PUSHFRAME");
    ASSERT_GE(push, 0);
    EXPECT_EQ(out.lines[push + 1], "POPFRAME");
}

TEST_F(FramesTest, UndefinedVariableIsAnInternalError)
{
    Output out =
        Generate(Program({Main("run", Block({Var("y", Ident("nope"))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(FramesTest, AssignmentToUndefinedVariableIsAnInternalError)
{
    Output out =
        Generate(Program({Main("run", Block({Assign("nope", Int(1))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(FramesTest, UnknownFunctionIsAnInternalError)
{
    // Neither a user function nor a built-in one.
    Output out = Generate(Program({Main("run", Block({CallStmt("nope")}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
