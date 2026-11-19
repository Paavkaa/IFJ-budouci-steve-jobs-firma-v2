// Tests for source code run through the parser and the code generator, the
// way main.c chains them (#66), and for the literal () the parser builds.
// There is no semantic analysis yet, so the programs avoid everything that
// needs a resolved type (arithmetic, print, toStr).
#include "codegen_test_util.h"

extern "C" {
#include "../src/lexer.h"
#include "../src/parser.h"
}

using namespace cg;

namespace {

using Lines = std::vector<std::string>;

class PipelineTest : public CodegenTest {
  protected:
    // Parses src and generates code from the AST; a parse error fails the
    // test and returns an empty output.
    static Output Translate(const std::string &src) {
        FILE *stream = tmpfile();
        EXPECT_NE(stream, nullptr);
        fwrite(src.data(), 1, src.size(), stream);
        rewind(stream);

        lexer_init(stream);
        Node *program = nullptr;
        int code = parser_parse(&program);
        lexer_cleanup();
        fclose(stream);

        EXPECT_EQ(code, 0) << src;
        if (code != 0) {
            return Output{};
        }
        return Generate(program);
    }

    static Lines Body(const Output &out, const std::string &label) {
        long at = out.Find("LABEL $" + label);
        EXPECT_GE(at, 0);
        if (at < 0) {
            return {};
        }
        long end = out.Find("RETURN", static_cast<size_t>(at));
        return Lines(out.lines.begin() + at + 1, out.lines.begin() + end + 1);
    }
};

TEST_F(PipelineTest, MainWithUnitBodyIsAnEmptyFunction) {
    Output out = Translate("import ifj26.*\n"
                           "@main def main(): Unit =\n"
                           "  ()\n");
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.lines.front(), ".IFJcode26");
    EXPECT_GE(out.Find("CALL $main"), 0);
    EXPECT_EQ(Body(out, "main"), (Lines{"PUSHFRAME", "POPFRAME", "RETURN"}));
}

TEST_F(PipelineTest, UnitLiteralInitializerIsNil) {
    Output out = Translate("import ifj26.*\n"
                           "@main def main(): Unit =\n"
                           "  val u = ()\n");
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Body(out, "main"),
              (Lines{"PUSHFRAME", "DEFVAR LF@u$1", "MOVE LF@u$1 nil@nil",
                     "POPFRAME", "RETURN"}));
}

TEST_F(PipelineTest, UnitLiteralArgumentIsNil) {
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

TEST_F(PipelineTest, ParsedLoopAndBranchCallAFunction) {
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
    EXPECT_EQ(
        Body(out, "main"),
        (Lines{"PUSHFRAME", "DEFVAR LF@i$1", "MOVE LF@i$1 int@0",
               "LABEL %while1_cond", "PUSHS LF@i$1", "PUSHS int@3", "LTS",
               "PUSHS bool@false", "JUMPIFEQS %while1_end", "CREATEFRAME",
               "DEFVAR TF@%p1", "MOVE TF@%p1 string@world", "CALL $greet",
               "MOVE LF@i$1 int@3", "JUMP %while1_cond", "LABEL %while1_end",
               "PUSHS LF@i$1", "PUSHS int@3", "EQS", "PUSHS bool@false",
               "JUMPIFEQS %if2_else", "CREATEFRAME", "DEFVAR TF@%p1",
               "MOVE TF@%p1 string@x", "CALL $greet", "JUMP %if2_end",
               "LABEL %if2_else", "LABEL %if2_end", "POPFRAME", "RETURN"}));
}

} // namespace
