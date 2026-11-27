// Tests for if used as an expression and as the result of a body (#174).
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #174, "Emit code for if expressions"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class IfExprTest : public CodegenTest
{
  protected:
    // The type semantic analysis resolved for an expression node
    static Node* Typed(Node* expr, Type type)
    {
        expr->type = type;
        return expr;
    }

    static Node* IfExpr(Node* cond, Node* then_body, Node* else_body, Type type)
    {
        Node* node = New(N_IF_EXPR);
        node->if_expr.cond = cond;
        node->if_expr.then_body = then_body;
        node->if_expr.else_body = else_body;
        return Typed(node, type);
    }

    static Node* IfStmt(Node* cond, Node* then_body, Node* else_body)
    {
        Node* node = New(N_IF_STMT);
        node->if_stmt.cond = cond;
        node->if_stmt.then_body = then_body;
        node->if_stmt.else_body = else_body;
        return node;
    }

    static Node* Return(Node* value)
    {
        Node* node = New(N_RETURN_STMT);
        node->return_stmt.value = value;
        return node;
    }

    static Node* BoolVar(const char* name)
    {
        return Typed(Ident(name), TY_BOOL);
    }

    // The instructions of function label, from PUSHFRAME to the first
    // RETURN
    static Lines Body(const Output& out, const std::string& label)
    {
        long at = out.Find("LABEL $" + label);
        EXPECT_GE(at, 0);
        if (at < 0)
        {
            return {};
        }
        long end = out.Find("RETURN", static_cast<size_t>(at));
        return Lines(out.lines.begin() + at + 1, out.lines.begin() + end + 1);
    }
};

TEST_F(IfExprTest, OneLineBranchesLeaveTheirValue)
{
    // var r = if b then 1 else 2
    Node* value = IfExpr(BoolVar("b"), Int(1), Int(2), TY_INT);
    Output out = Generate(
        Program({Main("run", Block({Var("b", Bool(true)), Var("r", value)}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "run"),
              (Lines{"PUSHFRAME", "DEFVAR LF@b$1", "DEFVAR LF@r$2",
                     "MOVE LF@b$1 bool@true", "PUSHS LF@b$1",
                     "PUSHS bool@false", "JUMPIFEQS %if1_else", "PUSHS int@1",
                     "JUMP %if1_end", "LABEL %if1_else", "PUSHS int@2",
                     "LABEL %if1_end", "POPS LF@r$2", "POPFRAME", "RETURN"}));
}

TEST_F(IfExprTest, BlockBranchRunsItsStatementsAndTheLastGivesTheValue)
{
    // var r = if b then { val t = 10; t } else 2
    Node* then_body =
        Block({Var("t", Int(10), false), ExprStmt(Typed(Ident("t"), TY_INT))});
    Node* value = IfExpr(BoolVar("b"), then_body, Int(2), TY_INT);
    Output out = Generate(
        Program({Main("run", Block({Var("b", Bool(true)), Var("r", value)}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    Lines body = Body(out, "run");
    // t is declared with the other locals, right after PUSHFRAME
    EXPECT_EQ(Lines(body.begin(), body.begin() + 4),
              (Lines{"PUSHFRAME", "DEFVAR LF@b$1", "DEFVAR LF@r$2",
                     "DEFVAR LF@t$3"}));
    long jump = out.Find("JUMPIFEQS %if1_else");
    ASSERT_GE(jump, 0);
    EXPECT_EQ(out.lines[jump + 1], "MOVE LF@t$3 int@10");
    EXPECT_EQ(out.lines[jump + 2], "PUSHS LF@t$3");
    EXPECT_EQ(out.lines[jump + 3], "JUMP %if1_end");
}

TEST_F(IfExprTest, ElseIfChainHasLabelsOfItsOwn)
{
    // if b then "a" else if b then "b" else "c"
    Node* inner = IfExpr(BoolVar("b"), String("b"), String("c"), TY_STRING);
    Node* value = IfExpr(BoolVar("b"), String("a"), inner, TY_STRING);
    Output out = Generate(
        Program({Main("run", Block({Var("b", Bool(true)), Var("r", value)}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long outer_else = out.Find("LABEL %if1_else");
    long inner_end = out.Find("LABEL %if2_end");
    long outer_end = out.Find("LABEL %if1_end");
    ASSERT_GE(outer_else, 0);
    EXPECT_GT(inner_end, outer_else);
    EXPECT_GT(outer_end, inner_end);
}

TEST_F(IfExprTest, BranchLocalsInsideALoopAreDeclaredOnce)
{
    // while b do { val v = if b then { val t = 1; t } else 2 }
    Node* then_body =
        Block({Var("t", Int(1), false), ExprStmt(Typed(Ident("t"), TY_INT))});
    Node* loop = New(N_WHILE_STMT);
    loop->while_stmt.cond = BoolVar("b");
    loop->while_stmt.body =
        Block({Var("v", IfExpr(BoolVar("b"), then_body, Int(2), TY_INT))});
    Output out =
        Generate(Program({Main("run", Block({Var("b", Bool(true)), loop}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    // a second DEFVAR of the same variable would be error 52 (Spec 7.4)
    EXPECT_EQ(out.Count("DEFVAR LF@t$3"), 1u);
    EXPECT_LT(out.Find("DEFVAR LF@t$3"), out.Find("LABEL %while1_cond"));
}

TEST_F(IfExprTest, ArgumentIsEvaluatedBeforeTheFrameOfTheCall)
{
    // twice(if b then 1 else 2)
    Node* twice =
        Func("twice", TY_INT, Typed(Bin(TOKEN_MUL, Ident("x"), Int(2)), TY_INT),
             {{Param("x", TY_INT)}});
    Node* arg = IfExpr(BoolVar("b"), Int(1), Int(2), TY_INT);
    Output out = Generate(Program(
        {Main("run", Block({Var("b", Bool(true)),
                            Var("r", Typed(Call("twice", {{arg}}), TY_INT))})),
         twice}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long end = out.Find("LABEL %if1_end");
    ASSERT_GE(end, 0);
    EXPECT_EQ(out.lines[end + 1], "CREATEFRAME");
    EXPECT_EQ(out.Find("POPS TF@%p1"), end + 3);
}

TEST_F(IfExprTest, LastIfOfAFunctionBodyGivesItsResult)
{
    // def pick(b: Boolean): Int = { if b then 1 else 2 } (Spec 2.3 rule 3)
    Node* last = IfStmt(BoolVar("b"), Block({ExprStmt(Typed(Int(1), TY_INT))}),
                        Block({ExprStmt(Typed(Int(2), TY_INT))}));
    Node* pick = Func("pick", TY_INT, Block({last}), {{Param("b", TY_BOOL)}});
    Output out = Generate(Program({Main("run", Block({})), pick}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "pick"),
              (Lines{"PUSHFRAME", "PUSHS LF@%p1", "PUSHS bool@false",
                     "JUMPIFEQS %if1_else", "PUSHS int@1", "JUMP %if1_end",
                     "LABEL %if1_else", "PUSHS int@2", "LABEL %if1_end",
                     "POPFRAME", "RETURN"}));
}

TEST_F(IfExprTest, LastIfWhoseBranchesReturnStillReturns)
{
    // every branch ends with return, the end of the if is never reached
    Node* last = IfStmt(BoolVar("b"), Block({Return(Typed(Int(1), TY_INT))}),
                        Block({Return(Typed(Int(2), TY_INT))}));
    Node* pick = Func("pick", TY_INT, Block({last}), {{Param("b", TY_BOOL)}});
    Output out = Generate(Program({Main("run", Block({})), pick}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long jump = out.Find("JUMPIFEQS %if1_else");
    ASSERT_GE(jump, 0);
    EXPECT_EQ(out.lines[jump + 1], "PUSHS int@1");
    EXPECT_EQ(out.lines[jump + 2], "POPFRAME");
    EXPECT_EQ(out.lines[jump + 3], "RETURN");
}

TEST_F(IfExprTest, LastIfOfAUnitFunctionStaysAStatement)
{
    Node* last = IfStmt(BoolVar("b"), Block({Var("x", Int(1))}),
                        Block({Var("y", Int(2))}));
    Output out =
        Generate(Program({Main("run", Block({Var("b", Bool(true)), last}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.Count("PUSHS int@1"), 0u);
    EXPECT_EQ(out.Count("MOVE LF@x$2 int@1"), 1u);
}

TEST_F(IfExprTest, IfExpressionWithoutElseIsAnInternalError)
{
    // semantic analysis requires else (error 6), so it never gets here
    Node* value = IfExpr(BoolVar("b"), Int(1), nullptr, TY_INT);
    Output out = Generate(
        Program({Main("run", Block({Var("b", Bool(true)), Var("r", value)}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
