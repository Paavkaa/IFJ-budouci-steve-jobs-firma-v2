// Tests for arithmetic operators (#57).
/*
 * AI coworked, refactor, tested:
 *   prompt: issues #57, "Emit arithmetic operators with type materialization",
 *   and #58, "Emit integer division rounding toward zero"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class ArithmeticTest : public CodegenTest
{
  protected:
    // Generates `var r = <expr>` in main (after `var i = 1; var d = 2.5`) and
    // returns the instructions between the last initialization and the final
    // POPS into r.
    static Lines Eval(Node* expr)
    {
        Output out = Generate(
            Program({Main("run", Block({Var("i", Int(1)), Var("d", Double(2.5)),
                                        Var("r", expr)}))}));
        EXPECT_EQ(out.rc, CODEGEN_OK);
        long start = out.Find("MOVE LF@d$2 float@0x1.4p+1");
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

    static Node* Neg(Node* operand, Type type)
    {
        Node* neg = New(N_UNARY_OP);
        neg->unary_op.op = TOKEN_MINUS;
        neg->unary_op.operand = operand;
        return Typed(neg, type);
    }
};

TEST_F(ArithmeticTest, AddInt)
{
    EXPECT_EQ(Eval(Typed(Bin(TOKEN_PLUS, Ident("i"), Int(2)), TY_INT)),
              (Lines{"PUSHS LF@i$1", "PUSHS int@2", "ADDS"}));
}

TEST_F(ArithmeticTest, SubtractDouble)
{
    EXPECT_EQ(Eval(Typed(Bin(TOKEN_MINUS, Ident("d"), Double(0.5)), TY_DOUBLE)),
              (Lines{"PUSHS LF@d$2", "PUSHS float@0x1p-1", "SUBS"}));
}

TEST_F(ArithmeticTest, MultiplyInt)
{
    EXPECT_EQ(Eval(Typed(Bin(TOKEN_MUL, Ident("i"), Int(3)), TY_INT)),
              (Lines{"PUSHS LF@i$1", "PUSHS int@3", "MULS"}));
}

TEST_F(ArithmeticTest, DivideDoubleUsesDiv)
{
    EXPECT_EQ(Eval(Typed(Bin(TOKEN_DIV, Ident("d"), Double(2.0)), TY_DOUBLE)),
              (Lines{"PUSHS LF@d$2", "PUSHS float@0x1p+1", "DIVS"}));
}

TEST_F(ArithmeticTest, DivideIntUsesIdiv)
{
    // The rounding correction around IDIV is tested in codegen_idiv_test
    Lines code = Eval(Typed(Bin(TOKEN_DIV, Ident("i"), Int(2)), TY_INT));
    EXPECT_EQ(
        std::count(code.begin(), code.end(), "IDIV GF@%tmp GF@%lhs GF@%rhs"),
        1);
    EXPECT_EQ(std::count(code.begin(), code.end(), "DIVS"), 0);
}

TEST_F(ArithmeticTest, IntOperandOfDoubleOperationIsConvertedWhereMarked)
{
    // i + d: semantic analysis wrapped i in a conversion node
    EXPECT_EQ(
        Eval(Typed(Bin(TOKEN_PLUS, Cast(Ident("i")), Ident("d")), TY_DOUBLE)),
        (Lines{"PUSHS LF@i$1", "INT2FLOATS", "PUSHS LF@d$2", "ADDS"}));
}

TEST_F(ArithmeticTest, NestedOperatorsFollowTheTree)
{
    // (i + 2) * 3
    Node* sum = Typed(Bin(TOKEN_PLUS, Ident("i"), Int(2)), TY_INT);
    EXPECT_EQ(
        Eval(Typed(Bin(TOKEN_MUL, sum, Int(3)), TY_INT)),
        (Lines{"PUSHS LF@i$1", "PUSHS int@2", "ADDS", "PUSHS int@3", "MULS"}));
}

TEST_F(ArithmeticTest, UnaryMinusMultipliesByMinusOne)
{
    EXPECT_EQ(Eval(Neg(Ident("i"), TY_INT)),
              (Lines{"PUSHS LF@i$1", "PUSHS int@-1", "MULS"}));
    EXPECT_EQ(Eval(Neg(Ident("d"), TY_DOUBLE)),
              (Lines{"PUSHS LF@d$2", "PUSHS float@-0x1p+0", "MULS"}));
}

TEST_F(ArithmeticTest, UnresolvedTypeIsAnInternalError)
{
    // The generator never guesses a type semantic analysis did not store
    Output out = Generate(Program(
        {Main("run", Block({Var("r", Bin(TOKEN_PLUS, Int(1), Int(2)))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(ArithmeticTest, NonNumericTypeIsAnInternalError)
{
    Output out = Generate(Program({Main(
        "run", Block({Var("r", Typed(Bin(TOKEN_MINUS, String("a"), String("b")),
                                     TY_STRING))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
