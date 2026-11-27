// Tests for toStr and toInt (#63).
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #63, "Emit code for toStr and toInt"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class ToStrTest : public CodegenTest
{
  protected:
    // Generates `var r = <expr>` in main and returns the instructions of the
    // built-in after its arguments: from DEFVAR TF@%r to the final POPS into
    // r.
    static Lines Eval(Node* expr)
    {
        Output out = Generate(Program({Main("run", Block({Var("r", expr)}))}));
        EXPECT_EQ(out.rc, CODEGEN_OK);
        long start = out.Find("DEFVAR TF@%r");
        long end = out.Find("POPS LF@r$1");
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

    static Node* ToStr(Node* value, Type type)
    {
        return Call("toStr", {{Typed(value, type)}});
    }
};

TEST_F(ToStrTest, IntUsesInt2str)
{
    EXPECT_EQ(Eval(ToStr(Int(42), TY_INT)),
              (Lines{"INT2STR TF@%r TF@%p1", "PUSHS TF@%r"}));
}

TEST_F(ToStrTest, DoubleUsesFloat2strNotWrite)
{
    // %.2f through FLOAT2STR, unlike the %a of print (Spec 4, p.9)
    EXPECT_EQ(Eval(ToStr(Double(1.2345), TY_DOUBLE)),
              (Lines{"FLOAT2STR TF@%r TF@%p1", "PUSHS TF@%r"}));
}

TEST_F(ToStrTest, StringIsCopied)
{
    EXPECT_EQ(Eval(ToStr(String("abc"), TY_STRING)),
              (Lines{"MOVE TF@%r TF@%p1", "PUSHS TF@%r"}));
}

TEST_F(ToStrTest, BooleanIsTrueOrFalse)
{
    EXPECT_EQ(
        Eval(ToStr(Bool(true), TY_BOOL)),
        (Lines{"MOVE TF@%r string@false",
               "JUMPIFEQ %tostr1_end TF@%p1 bool@false",
               "MOVE TF@%r string@true", "LABEL %tostr1_end", "PUSHS TF@%r"}));
}

TEST_F(ToStrTest, UnitIsParentheses)
{
    Output out = Generate(Program(
        {Main("run",
              Block({Var("r", Call("toStr", {{Typed(Call("u"), TY_UNIT)}}))})),
         Func("u", TY_UNIT, Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.Count("CALL $u"), 1u);
    EXPECT_EQ(out.Count("MOVE TF@%r string@()"), 1u);
}

TEST_F(ToStrTest, ToIntCutsOffTheFraction)
{
    EXPECT_EQ(Eval(Call("toInt", {{Double(-2.75)}})),
              (Lines{"FLOAT2INT TF@%r TF@%p1", "PUSHS TF@%r"}));
}

TEST_F(ToStrTest, ToStrOfAnExpressionTakesItsType)
{
    // toStr(i + 1) with i: Int, the type of the + node decides
    Node* sum = Typed(Bin(TOKEN_PLUS, Int(1), Int(2)), TY_INT);
    Lines code = Eval(Call("toStr", {{sum}}));
    ASSERT_FALSE(code.empty());
    EXPECT_EQ(code.front(), "INT2STR TF@%r TF@%p1");
}

TEST_F(ToStrTest, UnresolvedArgumentTypeIsAnInternalError)
{
    Output out = Generate(
        Program({Main("run", Block({Var("r", Call("toStr", {{Int(1)}}))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
