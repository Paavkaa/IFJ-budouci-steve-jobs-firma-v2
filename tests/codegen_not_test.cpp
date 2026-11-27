// Tests for the unary negation ! (#171).
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #171, "Emit code for unary negation !"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class NotTest : public CodegenTest
{
  protected:
    // Generates `var r = <expr>` in main (after `var b = true`) and returns
    // the instructions between the initialization of b and the final POPS
    // into r.
    static Lines Eval(Node* expr, std::initializer_list<Node*> functions = {})
    {
        Node* program = Program(
            {Main("run", Block({Var("b", Bool(true)), Var("r", expr)}))});
        for (Node* function : functions)
        {
            list_append(&program->program.items, function);
        }
        Output out = Generate(program);
        EXPECT_EQ(out.rc, CODEGEN_OK);
        long start = out.Find("MOVE LF@b$1 bool@true");
        long end = out.Find("POPS LF@r$2");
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

    static Node* Not(Node* operand)
    {
        Node* node = New(N_UNARY_OP);
        node->unary_op.op = TOKEN_NOT;
        node->unary_op.operand = operand;
        return Typed(node, TY_BOOL);
    }
};

TEST_F(NotTest, VariableIsNegatedOnTheStack)
{
    EXPECT_EQ(Eval(Not(Typed(Ident("b"), TY_BOOL))),
              (Lines{"PUSHS LF@b$1", "NOTS"}));
}

TEST_F(NotTest, LiteralIsNegatedOnTheStack)
{
    EXPECT_EQ(Eval(Not(Typed(Bool(false), TY_BOOL))),
              (Lines{"PUSHS bool@false", "NOTS"}));
}

TEST_F(NotTest, ComparisonInParenthesesIsNegatedAfterItIsEvaluated)
{
    // !(1 > 2): the parentheses leave no node, the comparison is the operand
    Node* cmp = Typed(Bin(TOKEN_GT, Int(1), Int(2)), TY_BOOL);
    EXPECT_EQ(Eval(Not(cmp)),
              (Lines{"PUSHS int@1", "PUSHS int@2", "GTS", "NOTS"}));
}

TEST_F(NotTest, CallResultIsNegatedAfterTheCall)
{
    Node* is_pos = Func("isPos", TY_BOOL,
                        Typed(Bin(TOKEN_GT, Ident("x"), Int(0)), TY_BOOL),
                        {{Param("x", TY_INT)}});
    Lines body =
        Eval(Not(Typed(Call("isPos", {{Int(-1)}}), TY_BOOL)), {is_pos});
    ASSERT_FALSE(body.empty());
    EXPECT_EQ(body.back(), "NOTS");
    long call =
        std::find(body.begin(), body.end(), "CALL $isPos") - body.begin();
    EXPECT_LT(call, static_cast<long>(body.size()) - 1);
}

TEST_F(NotTest, DoubleNegationNegatesTwice)
{
    EXPECT_EQ(Eval(Not(Not(Typed(Ident("b"), TY_BOOL)))),
              (Lines{"PUSHS LF@b$1", "NOTS", "NOTS"}));
}

TEST_F(NotTest, NegationWithoutBooleanTypeIsAnInternalError)
{
    // semantic analysis rejects ! on Int (error 6), so it never gets here
    Node* bad = Not(Typed(Int(1), TY_INT));
    bad->type = TY_INT;
    Output out = Generate(Program({Main("run", Block({Var("r", bad)}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
