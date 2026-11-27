// Tests for strLength and subStr (#64).
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #64, "Emit code for strLength and subStr"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class SubStrTest : public CodegenTest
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

    static Node* SubStr(int64_t start, int64_t end)
    {
        return Call("subStr", {{String("abcd"), Int(start), Int(end)}});
    }
};

TEST_F(SubStrTest, StrLengthIsStrlen)
{
    EXPECT_EQ(Eval(Call("strLength", {{String("abc")}})),
              (Lines{"CREATEFRAME", "DEFVAR TF@%p1", "MOVE TF@%p1 string@abc",
                     "DEFVAR TF@%r", "STRLEN TF@%r TF@%p1", "PUSHS TF@%r"}));
}

TEST_F(SubStrTest, SubStrChecksTheRangeThenAppendsCharacters)
{
    EXPECT_EQ(
        Eval(SubStr(1, 3)),
        (Lines{"CREATEFRAME", "DEFVAR TF@%p1", "MOVE TF@%p1 string@abcd",
               "DEFVAR TF@%p2", "MOVE TF@%p2 int@1", "DEFVAR TF@%p3",
               "MOVE TF@%p3 int@3", "DEFVAR TF@%r", "DEFVAR TF@%len",
               "STRLEN TF@%len TF@%p1", "DEFVAR TF@%bad",
               // start < 0
               "LT TF@%bad TF@%p2 int@0",
               "JUMPIFEQ %substr1_err TF@%bad bool@true",
               // end < 0
               "LT TF@%bad TF@%p3 int@0",
               "JUMPIFEQ %substr1_err TF@%bad bool@true",
               // start > end
               "GT TF@%bad TF@%p2 TF@%p3",
               "JUMPIFEQ %substr1_err TF@%bad bool@true",
               // start >= strLength(value)
               "LT TF@%bad TF@%p2 TF@%len",
               "JUMPIFEQ %substr1_err TF@%bad bool@false",
               // end > strLength(value)
               "GT TF@%bad TF@%p3 TF@%len",
               "JUMPIFEQ %substr1_err TF@%bad bool@true", "MOVE TF@%r string@",
               "DEFVAR TF@%c", "LABEL %substr1_loop",
               "JUMPIFEQ %substr1_end TF@%p2 TF@%p3",
               "GETCHAR TF@%c TF@%p1 TF@%p2", "CONCAT TF@%r TF@%r TF@%c",
               "ADD TF@%p2 TF@%p2 int@1", "JUMP %substr1_loop",
               "LABEL %substr1_err", "EXIT int@40", "LABEL %substr1_end",
               "PUSHS TF@%r"}));
}

TEST_F(SubStrTest, EqualStartAndEndLeaveTheLoopAtOnce)
{
    // start == end is tested before the first GETCHAR, so the result stays
    // the empty string
    Lines code = Eval(SubStr(2, 2));
    auto loop = std::find(code.begin(), code.end(), "LABEL %substr1_loop");
    ASSERT_NE(loop, code.end());
    EXPECT_EQ(*(loop - 2), "MOVE TF@%r string@");
    EXPECT_EQ(*(loop + 1), "JUMPIFEQ %substr1_end TF@%p2 TF@%p3");
}

TEST_F(SubStrTest, RangeErrorExitsWith40AndSkipsTheResult)
{
    Lines code = Eval(SubStr(3, 1));
    auto err = std::find(code.begin(), code.end(), "LABEL %substr1_err");
    ASSERT_NE(err, code.end());
    EXPECT_EQ(*(err - 1), "JUMP %substr1_loop");
    EXPECT_EQ(*(err + 1), "EXIT int@40");
}

TEST_F(SubStrTest, LabelsAreSharedWithOtherBuiltIns)
{
    Output out = Generate(Program(
        {Main("run", Block({Var("a", Call("readInt")), Var("b", SubStr(0, 1)),
                            Var("c", SubStr(0, 2))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.Count("LABEL %read1_end"), 1u);
    EXPECT_EQ(out.Count("LABEL %substr2_loop"), 1u);
    EXPECT_EQ(out.Count("LABEL %substr3_loop"), 1u);
}

TEST_F(SubStrTest, WrongArgumentCountIsAnInternalError)
{
    Output out = Generate(Program(
        {Main("run",
              Block({Var("r", Call("subStr", {{String("abcd"), Int(1)}}))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
