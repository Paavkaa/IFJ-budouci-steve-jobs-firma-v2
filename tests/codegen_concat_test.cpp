// Tests for string concatenation (#60).
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #60, "Emit string concatenation"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class ConcatTest : public CodegenTest
{
  protected:
    // Generates `var r = <expr>` in main (after `var s = "a"`) and returns
    // the instructions between the initialization of s and the final POPS
    // into r.
    static Lines Eval(Node* expr)
    {
        Output out = Generate(Program(
            {Main("run", Block({Var("s", String("a")), Var("r", expr)}))}));
        EXPECT_EQ(out.rc, CODEGEN_OK);
        long start = out.Find("MOVE LF@s$1 string@a");
        long end = out.Find("POPS LF@r$2");
        EXPECT_GE(start, 0);
        EXPECT_GT(end, start);
        if (start < 0 || end <= start)
        {
            return {};
        }
        return Lines(out.lines.begin() + start + 1, out.lines.begin() + end);
    }

    static Node* Plus(Node* lhs, Node* rhs, Type type = TY_STRING)
    {
        Node* plus = Bin(TOKEN_PLUS, lhs, rhs);
        plus->type = type;
        return plus;
    }
};

TEST_F(ConcatTest, PlusOnStringsIsConcat)
{
    EXPECT_EQ(
        Eval(Plus(Ident("s"), String("b"))),
        (Lines{"PUSHS LF@s$1", "PUSHS string@b", "POPS GF@%rhs", "POPS GF@%lhs",
               "CONCAT GF@%tmp GF@%lhs GF@%rhs", "PUSHS GF@%tmp"}));
}

TEST_F(ConcatTest, LiteralsKeepTheirEscapes)
{
    // Space, newline, '#' and '\' must be \xyz escapes in the target code
    Lines code = Eval(Plus(String("x y\n"), String("#\\")));
    ASSERT_GE(code.size(), 2u);
    EXPECT_EQ(code[0], "PUSHS string@x\\032y\\010");
    EXPECT_EQ(code[1], "PUSHS string@\\035\\092");
}

TEST_F(ConcatTest, ChainIsLeftToRight)
{
    // (s + "b") + "c"
    EXPECT_EQ(
        Eval(Plus(Plus(Ident("s"), String("b")), String("c"))),
        (Lines{"PUSHS LF@s$1", "PUSHS string@b", "POPS GF@%rhs", "POPS GF@%lhs",
               "CONCAT GF@%tmp GF@%lhs GF@%rhs", "PUSHS GF@%tmp",
               "PUSHS string@c", "POPS GF@%rhs", "POPS GF@%lhs",
               "CONCAT GF@%tmp GF@%lhs GF@%rhs", "PUSHS GF@%tmp"}));
}

TEST_F(ConcatTest, PlusOnNumbersIsStillAddition)
{
    Lines code = Eval(Plus(Int(1), Int(2), TY_INT));
    EXPECT_EQ(code, (Lines{"PUSHS int@1", "PUSHS int@2", "ADDS"}));
}

TEST_F(ConcatTest, PlusOnOtherTypesIsAnInternalError)
{
    Output out = Generate(Program({Main(
        "run", Block({Var("r", Plus(Bool(true), Bool(false), TY_BOOL))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
