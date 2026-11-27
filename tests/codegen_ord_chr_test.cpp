// Tests for ord and chr (#65).
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #65, "Emit code for ord and chr"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class OrdChrTest : public CodegenTest
{
  protected:
    // Generates `var r = <expr>` in main and returns the instructions between
    // the declaration of r and the final POPS into r.
    static Lines Eval(Node* expr)
    {
        Output out = Generate(Program({Main("run", Block({Var("r", expr)}))}));
        EXPECT_EQ(out.rc, CODEGEN_OK);
        long start = out.Find("DEFVAR LF@r$1");
        long end = out.Find("POPS LF@r$1");
        EXPECT_GE(start, 0);
        EXPECT_GT(end, start);
        if (start < 0 || end <= start)
        {
            return {};
        }
        return Lines(out.lines.begin() + start + 1, out.lines.begin() + end);
    }
};

TEST_F(OrdChrTest, OrdChecksTheIndexBeforeStri2int)
{
    EXPECT_EQ(Eval(Call("ord", {{String("abc"), Int(1)}})),
              (Lines{"CREATEFRAME", "DEFVAR TF@%p1", "MOVE TF@%p1 string@abc",
                     "DEFVAR TF@%p2", "MOVE TF@%p2 int@1", "DEFVAR TF@%r",
                     "MOVE TF@%r int@-1", "DEFVAR TF@%len",
                     "STRLEN TF@%len TF@%p1", "DEFVAR TF@%bad",
                     // index < 0
                     "LT TF@%bad TF@%p2 int@0",
                     "JUMPIFEQ %ord1_err TF@%bad bool@true",
                     // index >= strLength(value), the empty string included
                     "LT TF@%bad TF@%p2 TF@%len",
                     "JUMPIFEQ %ord1_err TF@%bad bool@false",
                     "STRI2INT TF@%r TF@%p1 TF@%p2", "LABEL %ord1_err",
                     "PUSHS TF@%r"}));
}

TEST_F(OrdChrTest, OrdNeverReachesStri2intWithABadIndex)
{
    // Both checks jump past STRI2INT, so it cannot fail with error 58
    Lines code = Eval(Call("ord", {{String(""), Int(0)}}));
    auto stri2int =
        std::find(code.begin(), code.end(), "STRI2INT TF@%r TF@%p1 TF@%p2");
    ASSERT_NE(stri2int, code.end());
    EXPECT_EQ(*(stri2int + 1), "LABEL %ord1_err");
    EXPECT_EQ(std::count(code.begin(), stri2int,
                         "JUMPIFEQ %ord1_err TF@%bad bool@true") +
                  std::count(code.begin(), stri2int,
                             "JUMPIFEQ %ord1_err TF@%bad bool@false"),
              2);
}

TEST_F(OrdChrTest, ChrReliesOnInt2char)
{
    // A code outside 0..127 ends with error 58 of INT2CHAR, as allowed
    EXPECT_EQ(Eval(Call("chr", {{Int(65)}})),
              (Lines{"CREATEFRAME", "DEFVAR TF@%p1", "MOVE TF@%p1 int@65",
                     "DEFVAR TF@%r", "INT2CHAR TF@%r TF@%p1", "PUSHS TF@%r"}));
}

TEST_F(OrdChrTest, ArgumentsMayBeExpressions)
{
    // chr(ord(s, 0)): the inner call finishes with its TF before the outer
    // one creates a new TF from the data stack
    Lines code = Eval(Call("chr", {{Call("ord", {{String("a"), Int(0)}})}}));
    auto label = std::find(code.begin(), code.end(), "LABEL %ord1_err");
    ASSERT_NE(label, code.end());
    EXPECT_EQ(
        Lines(label + 1, code.end()),
        (Lines{"PUSHS TF@%r", "CREATEFRAME", "DEFVAR TF@%p1", "POPS TF@%p1",
               "DEFVAR TF@%r", "INT2CHAR TF@%r TF@%p1", "PUSHS TF@%r"}));
}

TEST_F(OrdChrTest, WrongArgumentCountIsAnInternalError)
{
    Output out = Generate(Program(
        {Main("run", Block({Var("r", Call("ord", {{String("abc")}}))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
