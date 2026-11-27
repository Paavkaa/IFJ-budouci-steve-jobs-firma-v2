// Tests for while loops (#56).
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #56, "Emit labels and jumps for while"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class WhileTest : public CodegenTest
{
  protected:
    static Node* While(Node* cond, Node* body)
    {
        Node* loop = New(N_WHILE_STMT);
        loop->while_stmt.cond = cond;
        loop->while_stmt.body = body;
        return loop;
    }

    static Lines MainBody(const Output& out)
    {
        long label = out.Find("LABEL $run");
        EXPECT_GE(label, 0);
        if (label < 0)
        {
            return {};
        }
        return Lines(out.lines.begin() + label + 1, out.lines.end());
    }
};

TEST_F(WhileTest, ConditionIsTestedBeforeEveryIteration)
{
    // var i = 0; while i < 3 do i = 5
    Output out = Generate(
        Program({Main("run", Block({Var("i", Int(0)),
                                    While(Bin(TOKEN_LT, Ident("i"), Int(3)),
                                          Block({Assign("i", Int(5))}))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(MainBody(out),
              (Lines{"PUSHFRAME", "DEFVAR LF@i$1", "MOVE LF@i$1 int@0",
                     "LABEL %while1_cond", "PUSHS LF@i$1", "PUSHS int@3", "LTS",
                     "PUSHS bool@false", "JUMPIFEQS %while1_end",
                     "MOVE LF@i$1 int@5", "JUMP %while1_cond",
                     "LABEL %while1_end", "POPFRAME", "RETURN"}));
}

TEST_F(WhileTest, BodyLocalsAreDeclaredOnceBeforeTheLoop)
{
    // while .. do { var t = 1; var u = t } - a DEFVAR inside the loop would
    // fail with error 52 on the second iteration.
    Output out = Generate(Program({Main(
        "run",
        Block({While(Bin(TOKEN_LT, Int(1), Int(2)),
                     Block({Var("t", Int(1)), Var("u", Ident("t"))}))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long cond = out.Find("LABEL %while1_cond");
    long end = out.Find("LABEL %while1_end");
    ASSERT_GE(cond, 0);
    ASSERT_GT(end, cond);
    EXPECT_LT(out.Find("DEFVAR LF@t$1"), cond);
    EXPECT_LT(out.Find("DEFVAR LF@u$2"), cond);
    for (long i = cond; i < end; i++)
    {
        EXPECT_NE(out.lines[i].rfind("DEFVAR", 0), 0u) << out.lines[i];
    }
    EXPECT_GE(out.Find("MOVE LF@u$2 LF@t$1"), 0);
}

TEST_F(WhileTest, NestedLoopsGetDistinctLabels)
{
    Node* inner =
        While(Bin(TOKEN_LT, Int(3), Int(4)), Block({Var("b", Int(2))}));
    Output out = Generate(Program(
        {Main("run", Block({While(Bin(TOKEN_LT, Int(1), Int(2)),
                                  Block({Var("a", Int(1)), inner}))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(MainBody(out), (Lines{"PUSHFRAME",
                                    "DEFVAR LF@a$1",
                                    "DEFVAR LF@b$2",
                                    "LABEL %while1_cond",
                                    "PUSHS int@1",
                                    "PUSHS int@2",
                                    "LTS",
                                    "PUSHS bool@false",
                                    "JUMPIFEQS %while1_end",
                                    "MOVE LF@a$1 int@1",
                                    "LABEL %while2_cond",
                                    "PUSHS int@3",
                                    "PUSHS int@4",
                                    "LTS",
                                    "PUSHS bool@false",
                                    "JUMPIFEQS %while2_end",
                                    "MOVE LF@b$2 int@2",
                                    "JUMP %while2_cond",
                                    "LABEL %while2_end",
                                    "JUMP %while1_cond",
                                    "LABEL %while1_end",
                                    "POPFRAME",
                                    "RETURN"}));
}

TEST_F(WhileTest, IfAndWhileShareTheLabelCounter)
{
    Node* cond_if = Bin(TOKEN_LT, Int(1), Int(2));
    Node* cond_while = Bin(TOKEN_LT, Int(1), Int(2));
    Node* if_stmt = New(N_IF_STMT);
    if_stmt->if_stmt.cond = cond_if;
    if_stmt->if_stmt.then_body = Block({ExprStmt(Int(1))});
    Output both = Generate(Program(
        {Main("run", Block({if_stmt,
                            While(cond_while, Block({ExprStmt(Int(1))}))}))}));
    ASSERT_EQ(both.rc, CODEGEN_OK);
    EXPECT_GE(both.Find("LABEL %if1_end"), 0);
    EXPECT_GE(both.Find("LABEL %while2_cond"), 0);
}

TEST_F(WhileTest, LoopThatNeverRunsOnlyTestsTheCondition)
{
    // The structure is the same; with a false condition the first test jumps
    // to the end, so nothing of the body runs (zero iterations).
    Output out = Generate(
        Program({Main("run", Block({While(Bin(TOKEN_GT, Int(0), Int(1)),
                                          Block({ExprStmt(Int(1))}))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long cond = out.Find("LABEL %while1_cond");
    ASSERT_GE(cond, 0);
    EXPECT_EQ(out.lines[cond + 5], "JUMPIFEQS %while1_end");
}

TEST_F(WhileTest, ReturnInsideTheLoopLeavesTheFunction)
{
    Node* ret = New(N_RETURN_STMT);
    ret->return_stmt.value = Ident("n");
    Output out = Generate(Program(
        {Func("f", TY_INT,
              Block({While(Bin(TOKEN_LT, Ident("n"), Int(10)), Block({ret})),
                     ExprStmt(Int(0))}),
              {{Param("n", TY_INT)}}),
         Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long jump = out.Find("JUMPIFEQS %while1_end");
    ASSERT_GE(jump, 0);
    EXPECT_EQ(Lines(out.lines.begin() + jump + 1, out.lines.begin() + jump + 6),
              (Lines{"PUSHS LF@%p1", "POPFRAME", "RETURN", "JUMP %while1_cond",
                     "LABEL %while1_end"}));
}

TEST_F(WhileTest, CallInConditionRunsOnEveryTest)
{
    Output out = Generate(Program(
        {Func("more", TY_BOOL, Bool(false)),
         Main("run", Block({While(Bin(TOKEN_EQ, Call("more"), Bool(true)),
                                  Block({ExprStmt(Int(1))}))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long cond = out.Find("LABEL %while1_cond");
    long call = out.Find("CALL $more");
    long end = out.Find("JUMPIFEQS %while1_end");
    EXPECT_GT(call, cond);
    EXPECT_LT(call, end);
}

TEST_F(WhileTest, FailingConditionOrBodyIsAnInternalError)
{
    Output bad_cond = Generate(Program({Main(
        "run", Block({While(Ident("nope"), Block({ExprStmt(Int(1))}))}))}));
    EXPECT_EQ(bad_cond.rc, CODEGEN_ERR_INTERNAL);
    Output bad_body = Generate(Program({Main(
        "run", Block({While(Bool(true), Block({Assign("nope", Int(1))}))}))}));
    EXPECT_EQ(bad_body.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
