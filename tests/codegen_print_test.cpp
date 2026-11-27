// Tests for print (#61).
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #61, "Emit code for print"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class PrintTest : public CodegenTest
{
  protected:
    // Generates main with the given statements and returns its body: the
    // instructions between PUSHFRAME and the final POPFRAME.
    static Lines Body(std::initializer_list<Node*> stmts,
                      std::initializer_list<Node*> functions = {})
    {
        Node* program = Program({Main("run", Block(stmts))});
        for (Node* function : functions)
        {
            list_append(&program->program.items, function);
        }
        Output out = Generate(program);
        EXPECT_EQ(out.rc, CODEGEN_OK);
        long start = out.Find("LABEL $run");
        long end = out.Find("POPFRAME", start < 0 ? 0 : start);
        EXPECT_GE(start, 0);
        EXPECT_GT(end, start);
        if (start < 0 || end <= start)
        {
            return {};
        }
        return Lines(out.lines.begin() + start + 2, out.lines.begin() + end);
    }

    // The type semantic analysis resolved for an expression node
    static Node* Typed(Node* expr, Type type)
    {
        expr->type = type;
        return expr;
    }

    static Node* Print(Node* value)
    {
        return CallStmt("print", {{value}});
    }
};

TEST_F(PrintTest, IntGoesThroughWrite)
{
    EXPECT_EQ(Body({Print(Typed(Int(5), TY_INT))}),
              (Lines{"CREATEFRAME", "DEFVAR TF@%p1", "MOVE TF@%p1 int@5",
                     "DEFVAR TF@%r", "WRITE TF@%p1", "MOVE TF@%r nil@nil"}));
}

TEST_F(PrintTest, DoubleIsWrittenAsHexFloatNotThroughFloat2str)
{
    // print uses WRITE (%a), toStr uses FLOAT2STR (%.2f): two conversions
    Lines body = Body({Print(Typed(Double(1.5), TY_DOUBLE))});
    EXPECT_EQ(std::count(body.begin(), body.end(), "WRITE TF@%p1"), 1);
    EXPECT_EQ(
        std::count(body.begin(), body.end(), "MOVE TF@%p1 float@0x1.8p+0"), 1);
    for (const std::string& line : body)
    {
        EXPECT_EQ(line.find("FLOAT2STR"), std::string::npos) << line;
    }
}

TEST_F(PrintTest, StringAndBooleanGoThroughWrite)
{
    Lines body = Body({Print(Typed(String("a b"), TY_STRING)),
                       Print(Typed(Bool(true), TY_BOOL))});
    EXPECT_EQ(std::count(body.begin(), body.end(), "WRITE TF@%p1"), 2);
    EXPECT_EQ(
        std::count(body.begin(), body.end(), "MOVE TF@%p1 string@a\\032b"), 1);
}

TEST_F(PrintTest, UnitIsPrintedAsParenthesesAfterTheArgumentRuns)
{
    // print(u()) with a Unit function u: the call happens, then "()"
    Node* call = Typed(Call("u"), TY_UNIT);
    EXPECT_EQ(Body({Print(call)}, {Func("u", TY_UNIT, Block({}))}),
              (Lines{"CREATEFRAME", "CALL $u", "PUSHS nil@nil", "CREATEFRAME",
                     "DEFVAR TF@%p1", "POPS TF@%p1", "DEFVAR TF@%r",
                     "WRITE string@()", "MOVE TF@%r nil@nil"}));
}

TEST_F(PrintTest, NothingIsWrittenBesidesTheValue)
{
    // No separator, no newline (Spec 4, p.8)
    Lines body = Body({Print(Typed(Int(1), TY_INT))});
    EXPECT_EQ(std::count_if(body.begin(), body.end(),
                            [](const std::string& line)
                            { return line.rfind("WRITE", 0) == 0; }),
              1);
}

TEST_F(PrintTest, ValueOfPrintIsUnit)
{
    // val x = print(1): x holds (), i.e. nil
    Lines body = Body({Var("x", Call("print", {{Typed(Int(1), TY_INT)}}))});
    ASSERT_GE(body.size(), 2u);
    EXPECT_EQ(body[body.size() - 2], "PUSHS TF@%r");
    EXPECT_EQ(body.back(), "POPS LF@x$1");
}

TEST_F(PrintTest, UnresolvedArgumentTypeIsAnInternalError)
{
    Output out = Generate(Program({Main("run", Block({Print(Int(1))}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
