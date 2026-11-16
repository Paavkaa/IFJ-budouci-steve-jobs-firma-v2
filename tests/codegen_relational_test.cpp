// Tests for relational operators (#59).
#include "codegen_test_util.h"

using namespace cg;

namespace {

using Lines = std::vector<std::string>;

class RelationalTest : public CodegenTest {
  protected:
    // Generates `var r = <expr>` in main (after `var i = 1; var d = 2.5;
    // var s = "a"`) and returns the instructions between the last
    // initialization and the final POPS into r.
    static Lines Eval(Node *expr) {
        Output out = Generate(Program({Main(
            "run", Block({Var("i", Int(1)), Var("d", Double(2.5)),
                          Var("s", String("a")), Var("r", expr)}))}));
        EXPECT_EQ(out.rc, CODEGEN_OK);
        long start = out.Find("MOVE LF@s$3 string@a");
        long end = out.Find("POPS LF@r$4");
        EXPECT_GE(start, 0);
        EXPECT_GT(end, start);
        if (start < 0 || end <= start) {
            return {};
        }
        return Lines(out.lines.begin() + start + 1, out.lines.begin() + end);
    }
};

TEST_F(RelationalTest, LessThan) {
    EXPECT_EQ(Eval(Bin(TOKEN_LT, Ident("i"), Int(5))),
              (Lines{"PUSHS LF@i$1", "PUSHS int@5", "LTS"}));
}

TEST_F(RelationalTest, GreaterThan) {
    EXPECT_EQ(Eval(Bin(TOKEN_GT, Ident("i"), Int(5))),
              (Lines{"PUSHS LF@i$1", "PUSHS int@5", "GTS"}));
}

TEST_F(RelationalTest, Equal) {
    EXPECT_EQ(Eval(Bin(TOKEN_EQ, Ident("i"), Int(5))),
              (Lines{"PUSHS LF@i$1", "PUSHS int@5", "EQS"}));
}

TEST_F(RelationalTest, NotEqualIsNegatedEqual) {
    EXPECT_EQ(Eval(Bin(TOKEN_NEQ, Ident("i"), Int(5))),
              (Lines{"PUSHS LF@i$1", "PUSHS int@5", "EQS", "NOTS"}));
}

TEST_F(RelationalTest, LessOrEqualIsLessOrEqual) {
    EXPECT_EQ(Eval(Bin(TOKEN_LEQ, Ident("i"), Int(5))),
              (Lines{"PUSHS LF@i$1", "PUSHS int@5", "POPS GF@%rhs",
                     "POPS GF@%lhs", "PUSHS GF@%lhs", "PUSHS GF@%rhs", "LTS",
                     "PUSHS GF@%lhs", "PUSHS GF@%rhs", "EQS", "ORS"}));
}

TEST_F(RelationalTest, GreaterOrEqualIsGreaterOrEqual) {
    EXPECT_EQ(Eval(Bin(TOKEN_GEQ, Ident("i"), Int(5))),
              (Lines{"PUSHS LF@i$1", "PUSHS int@5", "POPS GF@%rhs",
                     "POPS GF@%lhs", "PUSHS GF@%lhs", "PUSHS GF@%rhs", "GTS",
                     "PUSHS GF@%lhs", "PUSHS GF@%rhs", "EQS", "ORS"}));
}

TEST_F(RelationalTest, ParkingVariablesAreDeclaredGlobally) {
    Output out = Generate(Program({Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long call = out.Find("CALL $run");
    long lhs = out.Find("DEFVAR GF@%lhs");
    long rhs = out.Find("DEFVAR GF@%rhs");
    EXPECT_GE(lhs, 0);
    EXPECT_GE(rhs, 0);
    EXPECT_LT(lhs, call);
    EXPECT_LT(rhs, call);
}

TEST_F(RelationalTest, IntOperandWidenedThroughCast) {
    // i < d: semantic analysis wraps i in a cast, both sides become float
    EXPECT_EQ(Eval(Bin(TOKEN_LT, Cast(Ident("i")), Ident("d"))),
              (Lines{"PUSHS LF@i$1", "INT2FLOATS", "PUSHS LF@d$2", "LTS"}));
}

TEST_F(RelationalTest, CastOfALiteral) {
    char expected[64];
    snprintf(expected, sizeof expected, "PUSHS float@%a", 2.5);
    EXPECT_EQ(Eval(Bin(TOKEN_EQ, Ident("d"), Cast(Int(3)))),
              (Lines{"PUSHS LF@d$2", "PUSHS int@3", "INT2FLOATS", "EQS"}));
    EXPECT_EQ(Eval(Bin(TOKEN_GT, Double(2.5), Ident("d"))),
              (Lines{expected, "PUSHS LF@d$2", "GTS"}));
}

TEST_F(RelationalTest, StringsCompareLexicographically) {
    // LT/GT/EQ compare strings directly (Spec 7.4.3, p.22)
    EXPECT_EQ(Eval(Bin(TOKEN_LT, Ident("s"), String("b c"))),
              (Lines{"PUSHS LF@s$3", "PUSHS string@b\\032c", "LTS"}));
}

TEST_F(RelationalTest, OperandsAreEvaluatedLeftToRight) {
    // f() == g() with FUNEXP: f is called first
    Output out = Generate(Program(
        {Func("f", TY_INT, Int(1)), Func("g", TY_INT, Int(2)),
         Main("run",
              Block({Var("r", Bin(TOKEN_EQ, Call("f"), Call("g")))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long f = out.Find("CALL $f");
    long g = out.Find("CALL $g");
    long eqs = out.Find("EQS");
    ASSERT_GE(f, 0);
    EXPECT_GT(g, f);
    EXPECT_GT(eqs, g);
    EXPECT_EQ(out.lines[eqs + 1], "POPS LF@r$1");
}

TEST_F(RelationalTest, ComparisonAsArgumentGoesThroughTheStack) {
    Output out = Generate(Program(
        {Func("f", TY_UNIT, Block({}), {{Param("b", TY_BOOL)}}),
         Main("run", Block({CallStmt("f", {{Bin(TOKEN_LT, Int(1), Int(2))}})}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long lts = out.Find("LTS");
    ASSERT_GE(lts, 0);
    EXPECT_EQ(Lines(out.lines.begin() + lts + 1, out.lines.begin() + lts + 5),
              (Lines{"CREATEFRAME", "DEFVAR TF@%p1", "POPS TF@%p1", "CALL $f"}));
}

TEST_F(RelationalTest, DiscardedComparisonIsPoppedIntoTheScratchVariable) {
    Output out = Generate(
        Program({Main("run", Block({ExprStmt(Bin(TOKEN_LT, Int(1), Int(2)))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long lts = out.Find("LTS");
    ASSERT_GE(lts, 0);
    EXPECT_EQ(out.lines[lts + 1], "POPS GF@%tmp");
}

TEST_F(RelationalTest, OtherCastIsAnInternalError) {
    // Double to Int is never implicit (Spec 1.3, p.4)
    Output out = Generate(Program(
        {Main("run", Block({Var("r", Cast(Double(1.5), TY_DOUBLE, TY_INT))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(RelationalTest, FailingCastOperandIsAnInternalError) {
    Output out =
        Generate(Program({Main("run", Block({Var("r", Cast(Ident("nope")))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(RelationalTest, FailingOperandIsAnInternalError) {
    Output out = Generate(Program(
        {Main("run", Block({Var("r", Bin(TOKEN_LT, Ident("nope"), Int(1)))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(RelationalTest, ArithmeticIsNotSupportedYet) {
    // Arithmetic comes with #57.
    Output out = Generate(
        Program({Main("run", Block({Var("r", Bin(TOKEN_PLUS, Int(1), Int(2)))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
