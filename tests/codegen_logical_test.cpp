// Tests for the short-circuit operators && and ||.
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #182, "Emit short-circuit code for && and ||"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class LogicalTest : public CodegenTest
{
  protected:
    // Generates `var r = <expr>` in main (after `var a = true; var b = false`)
    // and returns the instructions between the initialization of b and the
    // final POPS into r.
    static Lines Eval(Node* expr, std::initializer_list<Node*> functions = {})
    {
        Node* program = Program(
            {Main("run", Block({Var("a", Bool(true)), Var("b", Bool(false)),
                                Var("r", expr)}))});
        for (Node* function : functions)
        {
            list_append(&program->program.items, function);
        }
        Output out = Generate(program);
        EXPECT_EQ(out.rc, CODEGEN_OK);
        long start = out.Find("MOVE LF@b$2 bool@false");
        long end = out.Find("POPS LF@r$3");
        EXPECT_GE(start, 0);
        EXPECT_GT(end, start);
        if (start < 0 || end <= start)
        {
            return {};
        }
        return Lines(out.lines.begin() + start + 1, out.lines.begin() + end);
    }

    // The type semantic analysis resolved for an expression node
    static Node* Typed(Node* expr, Type type)
    {
        expr->type = type;
        return expr;
    }

    static Node* BoolVar(const char* name)
    {
        return Typed(Ident(name), TY_BOOL);
    }

    static Node* Logic(token_type_t op, Node* lhs, Node* rhs)
    {
        return Typed(Bin(op, lhs, rhs), TY_BOOL);
    }

    static long IndexOf(const Lines& lines, const std::string& line)
    {
        auto it = std::find(lines.begin(), lines.end(), line);
        return it == lines.end() ? -1 : it - lines.begin();
    }
};

TEST_F(LogicalTest, AndSkipsTheRightOperandWhenTheLeftIsFalse)
{
    EXPECT_EQ(
        Eval(Logic(TOKEN_AND, BoolVar("a"), BoolVar("b"))),
        (Lines{"PUSHS LF@a$1", "PUSHS bool@false", "JUMPIFEQS %and1_short",
               "PUSHS LF@b$2", "JUMP %and1_end", "LABEL %and1_short",
               "PUSHS bool@false", "LABEL %and1_end"}));
}

TEST_F(LogicalTest, OrSkipsTheRightOperandWhenTheLeftIsTrue)
{
    EXPECT_EQ(Eval(Logic(TOKEN_OR, BoolVar("a"), BoolVar("b"))),
              (Lines{"PUSHS LF@a$1", "PUSHS bool@true", "JUMPIFEQS %or1_short",
                     "PUSHS LF@b$2", "JUMP %or1_end", "LABEL %or1_short",
                     "PUSHS bool@true", "LABEL %or1_end"}));
}

TEST_F(LogicalTest, CallOnTheRightRunsOnlyAfterTheShortCircuitJump)
{
    // a && check(): check is not called when a is false (Spec 5.2, p.10)
    Node* check = Func("check", TY_BOOL, Typed(Bool(true), TY_BOOL), {{}});
    Lines body = Eval(
        Logic(TOKEN_AND, BoolVar("a"), Typed(Call("check"), TY_BOOL)), {check});
    long jump = IndexOf(body, "JUMPIFEQS %and1_short");
    long call = IndexOf(body, "CALL $check");
    ASSERT_GE(jump, 0);
    EXPECT_GT(call, jump);
    EXPECT_LT(call, IndexOf(body, "LABEL %and1_short"));
}

TEST_F(LogicalTest, NestedOperatorsHaveLabelsOfTheirOwn)
{
    // a || b && a, && binds tighter: a || (b && a)
    Node* inner = Logic(TOKEN_AND, BoolVar("b"), BoolVar("a"));
    Lines body = Eval(Logic(TOKEN_OR, BoolVar("a"), inner));
    EXPECT_EQ(std::count(body.begin(), body.end(), "LABEL %or1_short"), 1);
    EXPECT_EQ(std::count(body.begin(), body.end(), "LABEL %and2_short"), 1);
    // the whole && is the right operand of ||
    EXPECT_LT(IndexOf(body, "JUMPIFEQS %or1_short"),
              IndexOf(body, "JUMPIFEQS %and2_short"));
    EXPECT_LT(IndexOf(body, "LABEL %and2_end"), IndexOf(body, "JUMP %or1_end"));
}

TEST_F(LogicalTest, ConditionOfIfUsesTheResult)
{
    Node* cond = Logic(TOKEN_AND, BoolVar("a"), BoolVar("b"));
    Node* stmt = New(N_IF_STMT);
    stmt->if_stmt.cond = cond;
    stmt->if_stmt.then_body = Block({Var("x", Int(1))});
    Output out = Generate(Program({Main(
        "run", Block({Var("a", Bool(true)), Var("b", Bool(false)), stmt}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long end = out.Find("LABEL %and2_end");
    ASSERT_GE(end, 0);
    EXPECT_EQ(out.lines[end + 1], "PUSHS bool@false");
    EXPECT_EQ(out.lines[end + 2], "JUMPIFEQS %if1_end");
}

TEST_F(LogicalTest, NonBooleanOperandIsAnInternalError)
{
    // semantic analysis rejects 1 && a (error 6), so it never gets here
    Node* bad = Logic(TOKEN_AND, Typed(Int(1), TY_INT), BoolVar("a"));
    Output out = Generate(
        Program({Main("run", Block({Var("a", Bool(true)), Var("r", bad)}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
