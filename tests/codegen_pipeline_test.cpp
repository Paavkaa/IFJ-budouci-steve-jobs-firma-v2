// Tests for source code run through the parser, semantic analysis and the
// code generator, the way main.c chains them (#66), and for the literal ()
// the parser builds.
/*
 * AI coworked, refactor, tested:
 *   prompt: issues #66, "Route generated code to stdout and diagnostics to
 *   stderr", and #132, "Deliver the semantic analyser as a two-pass AST
 *   annotator"
 */
#include "codegen_test_util.h"

extern "C"
{
#include "../src/lexer.h"
#include "../src/parser.h"
#include "../src/semantic.h"
#include "../src/symtable.h"
}

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class PipelineTest : public CodegenTest
{
  protected:
    // Runs src through the phases before codegen and returns the exit code
    // of the first one that fails, 0 if all pass and *program is set.
    static int Analyze(const std::string& src, Node** program)
    {
        FILE* stream = tmpfile();
        EXPECT_NE(stream, nullptr);
        fwrite(src.data(), 1, src.size(), stream);
        rewind(stream);

        lexer_init(stream);
        int code = parser_parse(program);
        lexer_cleanup();
        fclose(stream);
        if (code != 0)
        {
            return code;
        }

        ScopeStack* scopes = scope_stack_new();
        EXPECT_NE(scopes, nullptr);
        code = semantic_analyze(*program, scopes);
        scope_stack_free(scopes);
        return code;
    }

    // Translates src like main.c; a failing phase fails the test and returns
    // an empty output.
    static Output Translate(const std::string& src)
    {
        Node* program = nullptr;
        int code = Analyze(src, &program);
        EXPECT_EQ(code, 0) << src;
        if (code != 0)
        {
            return Output{};
        }
        return Generate(program);
    }

    static Lines Body(const Output& out, const std::string& label)
    {
        long at = out.Find("LABEL $" + label);
        EXPECT_GE(at, 0);
        if (at < 0)
        {
            return {};
        }
        long end = out.Find("RETURN", static_cast<size_t>(at));
        return Lines(out.lines.begin() + at + 1, out.lines.begin() + end + 1);
    }
};

TEST_F(PipelineTest, MainWithUnitBodyIsAnEmptyFunction)
{
    Output out = Translate("import ifj26.*\n"
                           "@main def main(): Unit =\n"
                           "  ()\n");
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.lines.front(), ".IFJcode26");
    EXPECT_GE(out.Find("CALL $main"), 0);
    EXPECT_EQ(Body(out, "main"), (Lines{"PUSHFRAME", "POPFRAME", "RETURN"}));
}

TEST_F(PipelineTest, UnitLiteralInitializerIsNil)
{
    Output out = Translate("import ifj26.*\n"
                           "@main def main(): Unit =\n"
                           "  val u = ()\n");
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "main"),
              (Lines{"PUSHFRAME", "DEFVAR LF@u$1", "MOVE LF@u$1 nil@nil",
                     "POPFRAME", "RETURN"}));
}

TEST_F(PipelineTest, UnitLiteralArgumentIsNil)
{
    Output out = Translate("import ifj26.*\n"
                           "def id(u: Unit): Unit =\n"
                           "  return ()\n"
                           "@main def main(): Unit =\n"
                           "  id(())\n");
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "main"),
              (Lines{"PUSHFRAME", "CREATEFRAME", "DEFVAR TF@%p1",
                     "MOVE TF@%p1 nil@nil", "CALL $id", "POPFRAME", "RETURN"}));
}

TEST_F(PipelineTest, ParsedLoopAndBranchCallAFunction)
{
    Output out = Translate("import ifj26.*\n"
                           "def greet(name: String): Unit =\n"
                           "  val n = name\n"
                           "@main def main(): Unit =\n"
                           "  var i = 0\n"
                           "  while i < 3 do\n"
                           "    greet(\"world\")\n"
                           "    i = 3\n"
                           "  if i == 3 then\n"
                           "    greet(\"x\")\n"
                           "  else\n"
                           "    ()\n");
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "greet"),
              (Lines{"PUSHFRAME", "DEFVAR LF@n$1", "MOVE LF@n$1 LF@%p1",
                     "POPFRAME", "RETURN"}));
    EXPECT_EQ(Body(out, "main"), (Lines{"PUSHFRAME",
                                        "DEFVAR LF@i$1",
                                        "MOVE LF@i$1 int@0",
                                        "LABEL %while1_cond",
                                        "PUSHS LF@i$1",
                                        "PUSHS int@3",
                                        "LTS",
                                        "PUSHS bool@false",
                                        "JUMPIFEQS %while1_end",
                                        "CREATEFRAME",
                                        "DEFVAR TF@%p1",
                                        "MOVE TF@%p1 string@world",
                                        "CALL $greet",
                                        "MOVE LF@i$1 int@3",
                                        "JUMP %while1_cond",
                                        "LABEL %while1_end",
                                        "PUSHS LF@i$1",
                                        "PUSHS int@3",
                                        "EQS",
                                        "PUSHS bool@false",
                                        "JUMPIFEQS %if2_else",
                                        "CREATEFRAME",
                                        "DEFVAR TF@%p1",
                                        "MOVE TF@%p1 string@x",
                                        "CALL $greet",
                                        "JUMP %if2_end",
                                        "LABEL %if2_else",
                                        "LABEL %if2_end",
                                        "POPFRAME",
                                        "RETURN"}));
}

TEST_F(PipelineTest, ArithmeticUsesTheTypesOfSemanticAnalysis)
{
    Output out = Translate("import ifj26.*\n"
                           "@main def main(): Unit =\n"
                           "  val x = 1 + 2\n"
                           "  val d = 1.5 + 1\n");
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "main"),
              (Lines{"PUSHFRAME", "DEFVAR LF@x$1", "DEFVAR LF@d$2",
                     "PUSHS int@1", "PUSHS int@2", "ADDS", "POPS LF@x$1",
                     "PUSHS float@0x1.8p+0", "PUSHS int@1", "INT2FLOATS",
                     "ADDS", "POPS LF@d$2", "POPFRAME", "RETURN"}));
}

TEST_F(PipelineTest, PrintWritesItsArgument)
{
    Output out = Translate("import ifj26.*\n"
                           "@main def main(): Unit =\n"
                           "  print(\"hi\")\n");
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "main"),
              (Lines{"PUSHFRAME", "CREATEFRAME", "DEFVAR TF@%p1",
                     "MOVE TF@%p1 string@hi", "DEFVAR TF@%r", "WRITE TF@%p1",
                     "MOVE TF@%r nil@nil", "POPFRAME", "RETURN"}));
}

TEST_F(PipelineTest, SemanticErrorStopsTheTranslation)
{
    Node* program = nullptr;
    EXPECT_EQ(Analyze("import ifj26.*\n"
                      "@main def main(): Unit =\n"
                      "  print(y)\n",
                      &program),
              3);
    EXPECT_EQ(Analyze("import ifj26.*\n"
                      "@main def main(): Unit =\n"
                      "  val x = 1 + \"a\"\n",
                      &program),
              6);
}

} // namespace
