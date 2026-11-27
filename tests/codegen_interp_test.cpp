// Tests for interpolated strings (#81): source code through the parser,
// semantic analysis and the code generator.
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #81, "Implement INTERPOLATEDS"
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

class InterpTest : public CodegenTest
{
  protected:
    // Runs the phases before codegen on main with the given body and returns
    // the exit code of the first one that fails, 0 if all pass
    static int Analyze(const std::string& body, Node** program,
                       const std::string& functions = "")
    {
        std::string src = "import ifj26.*\n" + functions +
                          "@main def main(): Unit =\n" + body;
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

    // The instructions of main from PUSHFRAME to its RETURN
    static Lines MainBody(const std::string& body,
                          const std::string& functions = "")
    {
        Node* program = nullptr;
        int code = Analyze(body, &program, functions);
        EXPECT_EQ(code, 0) << body;
        if (code != 0)
        {
            return {};
        }
        Output out = Generate(program);
        EXPECT_EQ(out.rc, CODEGEN_OK);
        long at = out.Find("LABEL $main");
        long end = out.Find("RETURN", at < 0 ? 0 : static_cast<size_t>(at));
        if (at < 0 || end < at)
        {
            return {};
        }
        return Lines(out.lines.begin() + at + 1, out.lines.begin() + end + 1);
    }

    static long IndexOf(const Lines& lines, const std::string& line)
    {
        auto it = std::find(lines.begin(), lines.end(), line);
        return it == lines.end() ? -1 : it - lines.begin();
    }
};

TEST_F(InterpTest, TextAndValuesAreConvertedAndConcatenated)
{
    Lines body = MainBody("  val n = 26\n"
                          "  val t = s\"n=$n!\"\n");
    EXPECT_EQ(body,
              (Lines{"PUSHFRAME", "DEFVAR LF@n$1", "DEFVAR LF@t$2",
                     "MOVE LF@n$1 int@26", "PUSHS string@n=", "PUSHS LF@n$1",
                     "INT2STRS", "POPS GF@%rhs", "POPS GF@%lhs",
                     "CONCAT GF@%tmp GF@%lhs GF@%rhs", "PUSHS GF@%tmp",
                     "PUSHS string@!", "POPS GF@%rhs", "POPS GF@%lhs",
                     "CONCAT GF@%tmp GF@%lhs GF@%rhs", "PUSHS GF@%tmp",
                     "POPS LF@t$2", "POPFRAME", "RETURN"}));
}

TEST_F(InterpTest, EmptyInterpolationIsTheEmptyString)
{
    Lines body = MainBody("  val t = s\"\"\n");
    EXPECT_GE(IndexOf(body, "PUSHS string@"), 0);
    EXPECT_EQ(IndexOf(body, "CONCAT GF@%tmp GF@%lhs GF@%rhs"), -1);
}

TEST_F(InterpTest, DoubleIsConvertedLikeToStr)
{
    // %.2f through FLOAT2STRS, not the %a of print (Spec 5.6, p.13)
    Lines body = MainBody("  val t = s\"${1.2345}\"\n");
    EXPECT_GE(IndexOf(body, "FLOAT2STRS"), 0);
}

TEST_F(InterpTest, BooleanAndUnitGetTheirTextOfToStr)
{
    Lines body = MainBody("  val t = s\"${1 < 2}${()}\"\n");
    EXPECT_GE(IndexOf(body, "JUMPIFEQS %text1_true"), 0);
    EXPECT_GE(IndexOf(body, "PUSHS string@true"), 0);
    EXPECT_GE(IndexOf(body, "PUSHS string@false"), 0);
    EXPECT_GE(IndexOf(body, "PUSHS string@()"), 0);
}

TEST_F(InterpTest, PartsAreEvaluatedLeftToRight)
{
    Lines body = MainBody("  val t = s\"${f(1)}x${f(2)}\"\n",
                          "def f(x: Int): Int = x\n");
    long first = IndexOf(body, "MOVE TF@%p1 int@1");
    long text = IndexOf(body, "PUSHS string@x");
    long second = IndexOf(body, "MOVE TF@%p1 int@2");
    ASSERT_GE(first, 0);
    EXPECT_LT(first, text);
    EXPECT_LT(text, second);
}

TEST_F(InterpTest, NestedInterpolationIsAPartLikeAnyOther)
{
    Lines body = MainBody("  val n = 1\n"
                          "  val t = s\"a${s\"<$n>\"}b\"\n");
    EXPECT_GE(IndexOf(body, "PUSHS string@<"), 0);
    EXPECT_EQ(
        std::count(body.begin(), body.end(), "CONCAT GF@%tmp GF@%lhs GF@%rhs"),
        4);
}

TEST_F(InterpTest, UndefinedNameInAPartIsError3)
{
    Node* program = nullptr;
    EXPECT_EQ(Analyze("  val t = s\"$missing\"\n", &program), 3);
}

TEST_F(InterpTest, BadOperationInAPartIsError6)
{
    Node* program = nullptr;
    EXPECT_EQ(Analyze("  val t = s\"${1 + \"a\"}\"\n", &program), 6);
}

TEST_F(InterpTest, ResultIsAString)
{
    // an interpolated string where an Int is expected is a type error
    Node* program = nullptr;
    EXPECT_EQ(Analyze("  val t: Int = s\"x\"\n", &program), 6);
}

} // namespace
