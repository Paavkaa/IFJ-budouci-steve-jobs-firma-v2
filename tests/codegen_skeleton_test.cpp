// Tests for the IFJcode26 program skeleton (#52).
#include "codegen_test_util.h"

using namespace cg;

namespace {

class SkeletonTest : public CodegenTest {};

TEST_F(SkeletonTest, HeaderIsTheFirstLine) {
    Output out = Generate(Program({Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    ASSERT_FALSE(out.lines.empty());
    EXPECT_EQ(out.lines[0], ".IFJcode26");
    EXPECT_EQ(out.Count(".IFJcode26"), 1u);
}

TEST_F(SkeletonTest, EntryCallsMainUnderItsOwnNameAndThenExits) {
    Output out = Generate(
        Program({Func("helper", TY_UNIT, Block({})), Main("start", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long call = out.Find("CALL $start");
    ASSERT_GE(call, 1);
    EXPECT_EQ(out.lines[call - 1], "CREATEFRAME");
    EXPECT_EQ(out.lines[call + 1], "EXIT int@0");
}

TEST_F(SkeletonTest, FunctionsAreOnlyReachableThroughCall) {
    // Every function label comes after the entry's EXIT, so falling through
    // from the entry never runs a function body.
    Output out = Generate(
        Program({Func("first", TY_UNIT, Block({})), Main("run", Block({})),
                 Func("last", TY_UNIT, Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long exit = out.Find("EXIT int@0");
    ASSERT_GE(exit, 0);
    EXPECT_GT(out.Find("LABEL $first"), exit);
    EXPECT_GT(out.Find("LABEL $run"), exit);
    EXPECT_GT(out.Find("LABEL $last"), exit);
}

TEST_F(SkeletonTest, FunctionTakesOverAndReturnsItsFrame) {
    Output out = Generate(Program({Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long label = out.Find("LABEL $run");
    ASSERT_GE(label, 0);
    ASSERT_EQ(out.lines.size(), static_cast<size_t>(label) + 4);
    EXPECT_EQ(out.lines[label + 1], "PUSHFRAME");
    EXPECT_EQ(out.lines[label + 2], "POPFRAME");
    EXPECT_EQ(out.lines[label + 3], "RETURN");
}

TEST_F(SkeletonTest, PrintsNothingTheProgramDoesNotAskFor) {
    // Zadani 2.3: a single unexpected character fails the output comparison.
    Output out = Generate(
        Program({Func("helper", TY_UNIT, Block({})), Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    for (const std::string &line : out.lines) {
        EXPECT_NE(line.rfind("WRITE", 0), 0u) << line;
        EXPECT_NE(line.rfind("DPRINT", 0), 0u) << line;
        EXPECT_NE(line, "BREAK");
    }
    ASSERT_FALSE(out.text.empty());
    EXPECT_EQ(out.text.back(), '\n');
}

TEST_F(SkeletonTest, MissingMainIsAnInternalError) {
    Output out = Generate(Program({Func("helper", TY_UNIT, Block({}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
    EXPECT_TRUE(out.text.empty());
}

TEST_F(SkeletonTest, SecondMainIsAnInternalError) {
    Output out =
        Generate(Program({Main("one", Block({})), Main("two", Block({}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(SkeletonTest, RejectsSomethingOtherThanAProgram) {
    EXPECT_EQ(codegen_generate(nullptr, stdout), CODEGEN_ERR_INTERNAL);
    EXPECT_EQ(codegen_generate(Block({}), stdout), CODEGEN_ERR_INTERNAL);
}

TEST_F(SkeletonTest, UnsupportedTopLevelItemIsAnInternalError) {
    Node *ext = New(N_EXT_BLOCK);
    Output out = Generate(Program({Main("run", Block({})), ext}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(SkeletonTest, UnsupportedStatementIsAnInternalError) {
    Output out = Generate(Program({Main("run", Block({New(N_WHILE_STMT)}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(SkeletonTest, SingleLineBodyIsNotSupportedYet) {
    Node *lit = New(N_INT_LIT);
    Output out = Generate(Program({Func("f", TY_INT, lit), Main("run", Block({}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
