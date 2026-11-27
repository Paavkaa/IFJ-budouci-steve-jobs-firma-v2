// Tests for parameter passing and return values (#54).
/*
 * AI coworked, refactor, tested:
 *   prompt: issues #54, "Emit parameter passing and return values", and #177,
 *   "Emit code for value members toString, toInt, floor and length"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace {

class ParamsTest : public CodegenTest {
  protected:
    // Lines of function name from its PUSHFRAME to the end of the output.
    static std::vector<std::string> Body(const Output &out,
                                         const std::string &name) {
        long label = out.Find("LABEL $" + name);
        EXPECT_GE(label, 0) << name;
        if (label < 0) {
            return {};
        }
        std::vector<std::string> body;
        for (size_t i = static_cast<size_t>(label) + 1; i < out.lines.size();
             i++) {
            if (out.lines[i].rfind("LABEL $", 0) == 0) {
                break;
            }
            body.push_back(out.lines[i]);
        }
        return body;
    }

    static Node *Return(Node *value) {
        Node *ret = New(N_RETURN_STMT);
        ret->return_stmt.value = value;
        return ret;
    }

};

using Lines = std::vector<std::string>;

TEST_F(ParamsTest, ParametersAreReadFromTheCalleeFrame) {
    // def f(a: Int, b: String): Unit = { var c = b; var d = a }
    Output out = Generate(Program(
        {Func("f", TY_UNIT, Block({Var("c", Ident("b")), Var("d", Ident("a"))}),
              {{Param("a", TY_INT), Param("b", TY_STRING)}}),
         Main("run", Block({CallStmt("f", {{Int(1), String("x")}})}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "f"),
              (Lines{"PUSHFRAME", "DEFVAR LF@c$1", "DEFVAR LF@d$2",
                     "MOVE LF@c$1 LF@%p2", "MOVE LF@d$2 LF@%p1", "POPFRAME",
                     "RETURN"}));
}

TEST_F(ParamsTest, ParametersAreNumberedAcrossParameterLists) {
    // def add(a: Int)(b: Int): Unit = { var x = b }   (PARAMLISTS)
    Output out = Generate(Program(
        {Func("add", TY_UNIT, Block({Var("x", Ident("b"))}),
              {{Param("a", TY_INT)}, {Param("b", TY_INT)}}),
         Main("run", Block({CallStmt("add", {{Int(1)}, {Int(2)}})}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_GE(out.Find("MOVE LF@x$1 LF@%p2"), 0);
    long call = out.Find("CALL $add");
    ASSERT_GE(call, 5);
    EXPECT_EQ(Lines(out.lines.begin() + call - 5, out.lines.begin() + call),
              (Lines{"CREATEFRAME", "DEFVAR TF@%p1", "MOVE TF@%p1 int@1",
                     "DEFVAR TF@%p2", "MOVE TF@%p2 int@2"}));
}

TEST_F(ParamsTest, LocalShadowsAParameter) {
    // def f(a: Int): Unit = { var a = 2; var b = a }
    Output out = Generate(
        Program({Func("f", TY_UNIT,
                      Block({Var("a", Int(2)), Var("b", Ident("a"))}),
                      {{Param("a", TY_INT)}}),
                 Main("run", Block({CallStmt("f", {{Int(1)}})}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_GE(out.Find("MOVE LF@b$2 LF@a$1"), 0);
}

TEST_F(ParamsTest, TermArgumentsGoStraightIntoTheNewFrame) {
    Output out = Generate(Program(
        {Func("f", TY_UNIT, Block({}),
              {{Param("a", TY_INT), Param("b", TY_INT)}}),
         Main("run", Block({Var("x", Int(7)),
                            CallStmt("f", {{Int(1), Ident("x")}})}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "run"),
              (Lines{"PUSHFRAME", "DEFVAR LF@x$1", "MOVE LF@x$1 int@7",
                     "CREATEFRAME", "DEFVAR TF@%p1", "MOVE TF@%p1 int@1",
                     "DEFVAR TF@%p2", "MOVE TF@%p2 LF@x$1", "CALL $f",
                     "POPFRAME", "RETURN"}));
}

TEST_F(ParamsTest, NestedCallArgumentIsEvaluatedBeforeTheFrameIsCreated) {
    // f(g(), 2): g() runs CREATEFRAME itself, so f's frame is made afterwards
    // from the values left on the data stack, left to right (FUNEXP).
    Output out = Generate(Program(
        {Func("g", TY_INT, Int(5)),
         Func("f", TY_UNIT, Block({}),
              {{Param("a", TY_INT), Param("b", TY_INT)}}),
         Main("run", Block({CallStmt("f", {{Call("g"), Int(2)}})}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "run"),
              (Lines{"PUSHFRAME", "CREATEFRAME", "CALL $g", "PUSHS int@2",
                     "CREATEFRAME", "DEFVAR TF@%p1", "DEFVAR TF@%p2",
                     "POPS TF@%p2", "POPS TF@%p1", "CALL $f", "POPFRAME",
                     "RETURN"}));
}

TEST_F(ParamsTest, CallWithoutArgumentsDefinesNoParameters) {
    Output out = Generate(Program({Func("f", TY_UNIT, Block({})),
                                   Main("run", Block({CallStmt("f")}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "run"),
              (Lines{"PUSHFRAME", "CREATEFRAME", "CALL $f", "POPFRAME",
                     "RETURN"}));
}

TEST_F(ParamsTest, ReturnLeavesTheValueOnTheDataStack) {
    Output out = Generate(Program({Func("f", TY_INT, Block({Return(Int(5))})),
                                   Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "f"), (Lines{"PUSHFRAME", "PUSHS int@5", "POPFRAME",
                                     "RETURN", "POPFRAME", "RETURN"}));
}

TEST_F(ParamsTest, ReturnFromANestedBlockLeavesImmediately) {
    Output out = Generate(Program(
        {Func("f", TY_INT,
              Block({Block({Return(Int(1))}), ExprStmt(Int(2))})),
         Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "f"),
              (Lines{"PUSHFRAME", "PUSHS int@1", "POPFRAME", "RETURN",
                     "PUSHS int@2", "POPFRAME", "RETURN"}));
}

TEST_F(ParamsTest, LastExpressionIsTheResult) {
    // def f(): Int = { var a = 1; a }
    Output out = Generate(Program(
        {Func("f", TY_INT, Block({Var("a", Int(1)), ExprStmt(Ident("a"))})),
         Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "f"),
              (Lines{"PUSHFRAME", "DEFVAR LF@a$1", "MOVE LF@a$1 int@1",
                     "PUSHS LF@a$1", "POPFRAME", "RETURN"}));
}

TEST_F(ParamsTest, SingleLineBodyIsTheResult) {
    Output out = Generate(
        Program({Func("answer", TY_INT, Int(42)), Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "answer"),
              (Lines{"PUSHFRAME", "PUSHS int@42", "POPFRAME", "RETURN"}));
}

TEST_F(ParamsTest, LastCallStatementIsTheResult) {
    // def f(): Int = { g() } - the value of g stays on the stack for f's caller
    Output out = Generate(Program({Func("g", TY_INT, Int(1)),
                                   Func("f", TY_INT, Block({CallStmt("g")})),
                                   Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "f"), (Lines{"PUSHFRAME", "CREATEFRAME", "CALL $g",
                                     "POPFRAME", "RETURN"}));
}

TEST_F(ParamsTest, CallResultInitializesAVariable) {
    Output out = Generate(Program({Func("g", TY_INT, Int(1)),
                                   Main("run", Block({Var("x", Call("g"))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "run"),
              (Lines{"PUSHFRAME", "DEFVAR LF@x$1", "CREATEFRAME", "CALL $g",
                     "POPS LF@x$1", "POPFRAME", "RETURN"}));
}

TEST_F(ParamsTest, CallResultAssignedAndUsedAsArgument) {
    // x = g(); h(g())
    Output out = Generate(Program(
        {Func("g", TY_INT, Int(1)),
         Func("h", TY_UNIT, Block({}), {{Param("v", TY_INT)}}),
         Main("run", Block({Var("x", Int(0)), Assign("x", Call("g")),
                            CallStmt("h", {{Call("g")}})}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "run"),
              (Lines{"PUSHFRAME", "DEFVAR LF@x$1", "MOVE LF@x$1 int@0",
                     "CREATEFRAME", "CALL $g", "POPS LF@x$1", "CREATEFRAME",
                     "CALL $g", "CREATEFRAME", "DEFVAR TF@%p1", "POPS TF@%p1",
                     "CALL $h", "POPFRAME", "RETURN"}));
}

TEST_F(ParamsTest, IgnoredResultIsPoppedIntoTheScratchVariable) {
    Output out = Generate(Program({Func("g", TY_INT, Int(1)),
                                   Main("run", Block({CallStmt("g")}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "run"), (Lines{"PUSHFRAME", "CREATEFRAME", "CALL $g",
                                       "POPS GF@%tmp", "POPFRAME", "RETURN"}));
    long tmp = out.Find("DEFVAR GF@%tmp");
    ASSERT_GE(tmp, 0);
    EXPECT_LT(tmp, out.Find("CALL $run"));
}

TEST_F(ParamsTest, UnitFunctionResultIsNeverRead) {
    // A Unit callee leaves nothing, so a call statement pops nothing.
    Output out = Generate(Program({Func("u", TY_UNIT, Block({})),
                                   Main("run", Block({CallStmt("u")}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.Count("POPS GF@%tmp"), 0u);
    EXPECT_EQ(out.Count("PUSHS nil@nil"), 0u);
}

TEST_F(ParamsTest, UnitResultUsedAsAValueIsUnitLiteral) {
    // val u = unitFn() stores () as nil@nil
    Output out = Generate(Program({Func("u", TY_UNIT, Block({})),
                                   Main("run", Block({Var("v", Call("u"))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "run"),
              (Lines{"PUSHFRAME", "DEFVAR LF@v$1", "CREATEFRAME", "CALL $u",
                     "PUSHS nil@nil", "POPS LF@v$1", "POPFRAME", "RETURN"}));
}

TEST_F(ParamsTest, UnitFunctionDropsItsResult) {
    // Spec 2.3 rule 4: in a Unit function the result is evaluated and dropped,
    // return included.
    Output out = Generate(
        Program({Func("g", TY_INT, Int(1)),
                 Func("u", TY_UNIT,
                      Block({Var("x", Int(1)), Return(Call("g")),
                             ExprStmt(Ident("x"))})),
                 Main("run", Block({CallStmt("u")}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "u"),
              (Lines{"PUSHFRAME", "DEFVAR LF@x$1", "MOVE LF@x$1 int@1",
                     "CREATEFRAME", "CALL $g", "POPS GF@%tmp", "POPFRAME",
                     "RETURN", "POPFRAME", "RETURN"}));
}

TEST_F(ParamsTest, UnitFunctionEndingWithACallDropsItsResult) {
    Output out = Generate(Program({Func("g", TY_INT, Int(1)),
                                   Func("u", TY_UNIT, Block({CallStmt("g")})),
                                   Main("run", Block({}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "u"), (Lines{"PUSHFRAME", "CREATEFRAME", "CALL $g",
                                     "POPS GF@%tmp", "POPFRAME", "RETURN"}));
}

TEST_F(ParamsTest, BareReturnInUnitFunction) {
    Output out = Generate(
        Program({Main("run", Block({Return(nullptr), ExprStmt(Int(1))}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "run"),
              (Lines{"PUSHFRAME", "POPFRAME", "RETURN", "POPFRAME", "RETURN"}));
}

TEST_F(ParamsTest, BareReturnInNonUnitFunctionIsAnInternalError) {
    Output out = Generate(Program(
        {Func("f", TY_INT, Block({Return(nullptr)})), Main("run", Block({}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(ParamsTest, WrongArgumentCountIsAnInternalError) {
    Output out = Generate(
        Program({Func("f", TY_UNIT, Block({}), {{Param("a", TY_INT)}}),
                 Main("run", Block({CallStmt("f")}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(ParamsTest, UndefinedVariableAsArgumentIsAnInternalError) {
    Output out = Generate(
        Program({Func("f", TY_UNIT, Block({}), {{Param("a", TY_INT)}}),
                 Main("run", Block({CallStmt("f", {{Ident("nope")}})}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(ParamsTest, UnsupportedArgumentExpressionIsAnInternalError) {
    Output out = Generate(
        Program({Func("f", TY_UNIT, Block({}), {{Param("a", TY_INT)}}),
                 Main("run", Block({CallStmt("f", {{New(N_PARAM_LIST)}})}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(ParamsTest, UnsupportedDiscardedExpressionIsAnInternalError) {
    Output out =
        Generate(Program({Main("run", Block({ExprStmt(New(N_PARAM_LIST))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
