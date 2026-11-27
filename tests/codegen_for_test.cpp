// Tests for the for loop over an Int range (#173).
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #173, "Emit code for the for loop"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class ForTest : public CodegenTest
{
  protected:
    // The type semantic analysis resolved for an expression node
    static Node* Typed(Node* expr, Type type)
    {
        expr->type = type;
        return expr;
    }

    static Node* IntVar(const char* name)
    {
        return Typed(Ident(name), TY_INT);
    }

    static Node* For(const char* name, Node* from, RangeOp range, Node* to,
                     Node* step, Node* body,
                     std::initializer_list<Node*> guards = {})
    {
        Node* loop = New(N_FOR_STMT);
        loop->for_stmt.name = ast_strdup(name);
        loop->for_stmt.from = from;
        loop->for_stmt.range = range;
        loop->for_stmt.to = to;
        loop->for_stmt.step = step;
        loop->for_stmt.body = body;
        for (Node* guard : guards)
        {
            list_append(&loop->for_stmt.guards, guard);
        }
        return loop;
    }

    // The instructions of main between PUSHFRAME and the final POPFRAME
    static Lines Body(std::initializer_list<Node*> stmts)
    {
        Output out = Generate(Program({Main("run", Block(stmts))}));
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

    static long IndexOf(const Lines& lines, const std::string& line)
    {
        auto it = std::find(lines.begin(), lines.end(), line);
        return it == lines.end() ? -1 : it - lines.begin();
    }

    static size_t CountOf(const Lines& lines, const std::string& line)
    {
        return static_cast<size_t>(
            std::count(lines.begin(), lines.end(), line));
    }
};

TEST_F(ForTest, AscendingRangeStopsPastTheBound)
{
    // for i <- 1 to 3 do { val v = i }
    EXPECT_EQ(
        Body({For("i", Int(1), RANGE_TO, Int(3), nullptr,
                  Block({Var("v", IntVar("i"), false)}))}),
        (Lines{"DEFVAR LF@i$1", "DEFVAR LF@%to$1", "DEFVAR LF@%step$1",
               "DEFVAR LF@v$2", "MOVE LF@i$1 int@1", "MOVE LF@%to$1 int@3",
               "MOVE LF@%step$1 int@1", "LABEL %for1_cond", "PUSHS LF@i$1",
               "PUSHS LF@%to$1", "GTS", "PUSHS bool@true",
               "JUMPIFEQS %for1_end", "MOVE LF@v$2 LF@i$1", "LABEL %for1_next",
               "ADD LF@i$1 LF@i$1 LF@%step$1", "JUMP %for1_cond",
               "LABEL %for1_end"}));
}

TEST_F(ForTest, UntilStopsAtTheBound)
{
    Lines body = Body({For("i", Int(0), RANGE_UNTIL, Int(3), nullptr,
                           Block({Var("v", IntVar("i"), false)}))});
    long cond = IndexOf(body, "LABEL %for1_cond");
    ASSERT_GE(cond, 0);
    EXPECT_EQ(Lines(body.begin() + cond + 1, body.begin() + cond + 7),
              (Lines{"PUSHS LF@i$1", "PUSHS LF@%to$1", "LTS", "NOTS",
                     "PUSHS bool@true", "JUMPIFEQS %for1_end"}));
}

TEST_F(ForTest, NegativeLiteralStepGoesDown)
{
    // for i <- 10 to 1 by -3: no runtime test of the step
    Lines body = Body({For("i", Int(10), RANGE_TO, Int(1), Int(-3),
                           Block({Var("v", IntVar("i"), false)}))});
    EXPECT_EQ(IndexOf(body, "EXIT int@40"), -1);
    EXPECT_GE(IndexOf(body, "MOVE LF@%step$1 int@-3"), 0);
    long cond = IndexOf(body, "LABEL %for1_cond");
    ASSERT_GE(cond, 0);
    EXPECT_EQ(body[cond + 3], "LTS");
    EXPECT_EQ(IndexOf(body, "GTS"), -1);
}

TEST_F(ForTest, StepFromAnExpressionIsCheckedForZeroAndItsSign)
{
    // for i <- 1 to 5 by s: zero ends the program with 40 (Spec 5.3, p.11)
    Node* loop = For("i", Int(1), RANGE_TO, Int(5), IntVar("s"),
                     Block({Var("v", IntVar("i"), false)}));
    Lines body = Body({Var("s", Int(2), false), loop});
    long exit = IndexOf(body, "EXIT int@40");
    ASSERT_GE(exit, 1);
    EXPECT_EQ(body[exit - 1], "JUMPIFNEQ %for1_ok LF@%step$2 int@0");
    EXPECT_EQ(body[exit + 1], "LABEL %for1_ok");
    EXPECT_LT(exit, IndexOf(body, "LABEL %for1_cond"));
    // both directions, chosen by the sign of the step
    EXPECT_GE(IndexOf(body, "JUMPIFEQS %for1_down"), 0);
    EXPECT_EQ(CountOf(body, "JUMPIFEQS %for1_end"), 2u);
    EXPECT_GE(IndexOf(body, "GTS"), 0);
    EXPECT_GE(IndexOf(body, "LABEL %for1_body"), 0);
}

TEST_F(ForTest, FailedGuardSkipsTheBodyButNotTheStep)
{
    // for i <- 0 until 10 if i != 3 do ...
    Node* guard = Typed(Bin(TOKEN_NEQ, IntVar("i"), Int(3)), TY_BOOL);
    Lines body = Body({For("i", Int(0), RANGE_UNTIL, Int(10), nullptr,
                           Block({Var("v", IntVar("i"), false)}), {guard})});
    long skip = IndexOf(body, "JUMPIFEQS %for1_next");
    ASSERT_GE(skip, 0);
    EXPECT_EQ(body[skip - 1], "PUSHS bool@false");
    EXPECT_LT(skip, IndexOf(body, "MOVE LF@v$2 LF@i$1"));
    EXPECT_LT(IndexOf(body, "LABEL %for1_next"),
              IndexOf(body, "ADD LF@i$1 LF@i$1 LF@%step$1"));
}

TEST_F(ForTest, BoundsReadTheOuterVariableTheLoopShadows)
{
    // val i = 5; for i <- i to 10 do { val v = i }; val w = i
    Lines body = Body({Var("i", Int(5), false),
                       For("i", IntVar("i"), RANGE_TO, Int(10), nullptr,
                           Block({Var("v", IntVar("i"), false)})),
                       Var("w", IntVar("i"), false)});
    EXPECT_GE(IndexOf(body, "MOVE LF@i$2 LF@i$1"), 0);
    EXPECT_GE(IndexOf(body, "MOVE LF@v$3 LF@i$2"), 0);
    // after the loop the outer i is visible again
    EXPECT_GE(IndexOf(body, "MOVE LF@w$4 LF@i$1"), 0);
}

TEST_F(ForTest, NestedLoopsHaveLabelsAndHiddenVariablesOfTheirOwn)
{
    Node* inner = For("j", IntVar("i"), RANGE_TO, Int(3), nullptr,
                      Block({Var("v", IntVar("j"), false)}));
    Lines body =
        Body({For("i", Int(1), RANGE_TO, Int(3), nullptr, Block({inner}))});
    EXPECT_EQ(CountOf(body, "DEFVAR LF@%to$1"), 1u);
    EXPECT_EQ(CountOf(body, "DEFVAR LF@%to$2"), 1u);
    EXPECT_EQ(CountOf(body, "LABEL %for1_end"), 1u);
    EXPECT_EQ(CountOf(body, "LABEL %for2_end"), 1u);
    // every DEFVAR comes before the first loop label (error 52 otherwise)
    long first_label = IndexOf(body, "LABEL %for1_cond");
    for (long k = first_label; k < static_cast<long>(body.size()); k++)
    {
        EXPECT_NE(body[k].rfind("DEFVAR", 0), 0u) << body[k];
    }
}

} // namespace
