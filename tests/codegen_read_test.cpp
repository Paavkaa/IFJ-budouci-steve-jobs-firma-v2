// Tests for readLine, readInt and readDouble (#62) and readBoolean (#172).
/*
 * AI coworked, refactor, tested:
 *   prompt: issues #62, "Emit code for readLine, readInt and readDouble", and
 *   #172, "Emit code for readBoolean"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class ReadTest : public CodegenTest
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

TEST_F(ReadTest, ReadIntReturnsZeroForUnusableInput)
{
    EXPECT_EQ(Eval(Call("readInt")),
              (Lines{"CREATEFRAME", "DEFVAR TF@%r", "READ TF@%r int",
                     "JUMPIFNEQ %read1_end TF@%r nil@nil", "MOVE TF@%r int@0",
                     "LABEL %read1_end", "PUSHS TF@%r"}));
}

TEST_F(ReadTest, ReadLineReturnsEmptyStringAtEof)
{
    EXPECT_EQ(Eval(Call("readLine")),
              (Lines{"CREATEFRAME", "DEFVAR TF@%r", "READ TF@%r string",
                     "JUMPIFNEQ %read1_end TF@%r nil@nil", "MOVE TF@%r string@",
                     "LABEL %read1_end", "PUSHS TF@%r"}));
}

TEST_F(ReadTest, ReadDoubleReturnsZeroForUnusableInput)
{
    EXPECT_EQ(
        Eval(Call("readDouble")),
        (Lines{"CREATEFRAME", "DEFVAR TF@%r", "READ TF@%r float",
               "JUMPIFNEQ %read1_end TF@%r nil@nil", "MOVE TF@%r float@0x0p+0",
               "LABEL %read1_end", "PUSHS TF@%r"}));
}

TEST_F(ReadTest, ReadBooleanReturnsFalseForUnusableInput)
{
    // READ gives nil for anything but "true"/"false" and at EOF (BOOLTHEN)
    EXPECT_EQ(
        Eval(Call("readBoolean")),
        (Lines{"CREATEFRAME", "DEFVAR TF@%r", "READ TF@%r bool",
               "JUMPIFNEQ %read1_end TF@%r nil@nil", "MOVE TF@%r bool@false",
               "LABEL %read1_end", "PUSHS TF@%r"}));
}

TEST_F(ReadTest, ReadBooleanWithAnArgumentIsAnInternalError)
{
    // semantic analysis rejects it (error 5), so it never gets here
    Output out = Generate(Program(
        {Main("run", Block({Var("r", Call("readBoolean", {{Int(1)}}))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(ReadTest, UnusedResultIsReadButNotPushed)
{
    // readLine() as a statement skips one line of input
    Output out = Generate(Program({Main(
        "run", Block({CallStmt("readLine"), ExprStmt(Call("readInt"))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.Count("READ TF@%r string"), 1u);
    EXPECT_EQ(out.Count("READ TF@%r int"), 1u);
    EXPECT_EQ(out.Count("PUSHS TF@%r"), 0u);
    EXPECT_EQ(out.Count("POPS GF@%tmp"), 0u);
}

TEST_F(ReadTest, EveryReadHasLabelsOfItsOwn)
{
    // Labels share one namespace (Spec 7.4.8, p.24)
    Output out =
        Generate(Program({Main("run", Block({Var("a", Call("readInt")),
                                             Var("b", Call("readInt"))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.Count("LABEL %read1_end"), 1u);
    EXPECT_EQ(out.Count("LABEL %read2_end"), 1u);
}

TEST_F(ReadTest, ReadIsDoneBeforeTheFrameOfAnOuterCall)
{
    // The built-in uses TF, so it must finish before the call that takes its
    // result as an argument creates its own TF.
    Output out = Generate(Program(
        {Func("twice", TY_INT, Ident("n"), {{Param("n", TY_INT)}}),
         Main("run", Block({Var("r", Call("twice", {{Call("readInt")}}))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long push = out.Find("PUSHS TF@%r");
    ASSERT_GE(push, 0);
    EXPECT_EQ(Lines(out.lines.begin() + push + 1, out.lines.begin() + push + 6),
              (Lines{"CREATEFRAME", "DEFVAR TF@%p1", "POPS TF@%p1",
                     "CALL $twice", "POPS LF@r$1"}));
}

TEST_F(ReadTest, ArgumentsAreAnInternalError)
{
    // Wrong argument count is error 5 of semantic analysis
    Output out = Generate(
        Program({Main("run", Block({CallStmt("readInt", {{Int(1)}})}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
