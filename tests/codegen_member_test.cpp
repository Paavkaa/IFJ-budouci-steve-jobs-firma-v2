// Tests for the value members toString, toInt, floor and length (#177).
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #177, "Emit code for value members toString, toInt, floor and
 *   length"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class MemberTest : public CodegenTest
{
  protected:
    // Generates `var r = <expr>` in main (after `var s = "abc"` and
    // `var d = -3.75`) and returns the instructions between the
    // initialization of d and the final POPS into r.
    static Lines Eval(Node* expr, std::initializer_list<Node*> functions = {})
    {
        Node* program = Program(
            {Main("run", Block({Var("s", String("abc")),
                                Var("d", Double(-3.75)), Var("r", expr)}))});
        for (Node* function : functions)
        {
            list_append(&program->program.items, function);
        }
        Output out = Generate(program);
        EXPECT_EQ(out.rc, CODEGEN_OK);
        long start = out.Find("MOVE LF@d$2 float@-0x1.ep+1");
        long end = out.Find("POPS LF@r$3");
        EXPECT_GE(start, 0);
        EXPECT_GT(end, start);
        if (start < 0 || end <= start)
        {
            return {};
        }
        return Lines(out.lines.begin() + start + 1, out.lines.begin() + end);
    }

    // The type semantic analysis resolved for an expression node
    static Node* Typed(Node* expr, Type type)
    {
        expr->type = type;
        return expr;
    }

    // receiver.name without an argument list, of the resolved type
    static Node* Member(Node* receiver, const char* name, Type type)
    {
        Node* member = New(N_MEMBER);
        member->member.receiver = receiver;
        member->member.name = ast_strdup(name);
        return Typed(member, type);
    }

    // The instructions every member starts with after its receiver is on
    // the data stack
    static Lines Frame()
    {
        return {"CREATEFRAME", "DEFVAR TF@%p1", "POPS TF@%p1", "DEFVAR TF@%r"};
    }

    static Lines Join(std::initializer_list<Lines> parts)
    {
        Lines all;
        for (const Lines& part : parts)
        {
            all.insert(all.end(), part.begin(), part.end());
        }
        return all;
    }
};

TEST_F(MemberTest, LengthOfStringIsStrlen)
{
    EXPECT_EQ(Eval(Member(Typed(Ident("s"), TY_STRING), "length", TY_INT)),
              Join({{"PUSHS LF@s$1"},
                    Frame(),
                    {"STRLEN TF@%r TF@%p1", "PUSHS TF@%r"}}));
}

TEST_F(MemberTest, LengthOfLiteral)
{
    // "hello".length
    Lines body =
        Eval(Member(Typed(String("hello"), TY_STRING), "length", TY_INT));
    ASSERT_FALSE(body.empty());
    EXPECT_EQ(body.front(), "PUSHS string@hello");
}

TEST_F(MemberTest, ToIntOfDoubleCutsTheFraction)
{
    EXPECT_EQ(Eval(Member(Typed(Ident("d"), TY_DOUBLE), "toInt", TY_INT)),
              Join({{"PUSHS LF@d$2"},
                    Frame(),
                    {"FLOAT2INT TF@%r TF@%p1", "PUSHS TF@%r"}}));
}

TEST_F(MemberTest, FloorGoesOneLowerAfterCuttingANegativeFraction)
{
    EXPECT_EQ(Eval(Member(Typed(Ident("d"), TY_DOUBLE), "floor", TY_DOUBLE)),
              Join({{"PUSHS LF@d$2"},
                    Frame(),
                    {"DEFVAR TF@%i", "DEFVAR TF@%cut", "DEFVAR TF@%bad",
                     "MOVE TF@%r TF@%p1", "LT TF@%bad TF@%p1 float@0x1p+52",
                     "JUMPIFEQ %floor1_end TF@%bad bool@false",
                     "GT TF@%bad TF@%p1 float@-0x1p+52",
                     "JUMPIFEQ %floor1_end TF@%bad bool@false",
                     "FLOAT2INT TF@%i TF@%p1", "INT2FLOAT TF@%cut TF@%i",
                     "JUMPIFEQ %floor1_end TF@%cut TF@%p1",
                     "MOVE TF@%r TF@%cut", "GT TF@%bad TF@%r TF@%p1",
                     "JUMPIFEQ %floor1_end TF@%bad bool@false",
                     "SUB TF@%r TF@%r float@0x1p+0", "LABEL %floor1_end",
                     "PUSHS TF@%r"}}));
}

TEST_F(MemberTest, FloorReturnsAValueWithoutAFractionBeforeFloat2Int)
{
    // From 2^52 up a Double is whole and FLOAT2INT would overflow int64, so
    // both bounds jump to the end with the receiver as the result
    Lines body = Eval(Member(Typed(Ident("d"), TY_DOUBLE), "floor", TY_DOUBLE));
    auto at = [&](const std::string& line)
    { return std::find(body.begin(), body.end(), line) - body.begin(); };
    const auto convert = at("FLOAT2INT TF@%i TF@%p1");
    EXPECT_LT(at("LT TF@%bad TF@%p1 float@0x1p+52"), convert);
    EXPECT_LT(at("GT TF@%bad TF@%p1 float@-0x1p+52"), convert);
    EXPECT_LT(at("MOVE TF@%r TF@%p1"), convert);
    EXPECT_LT(convert, static_cast<long>(body.size()));
}

TEST_F(MemberTest, ToStringConvertsByTheReceiverType)
{
    // like toStr: Double through FLOAT2STR (%.2f), not WRITE
    Lines of_double =
        Eval(Member(Typed(Ident("d"), TY_DOUBLE), "toString", TY_STRING));
    EXPECT_NE(
        std::find(of_double.begin(), of_double.end(), "FLOAT2STR TF@%r TF@%p1"),
        of_double.end());
    ast_release_all();

    Lines of_int = Eval(Member(Typed(Int(5), TY_INT), "toString", TY_STRING));
    EXPECT_NE(std::find(of_int.begin(), of_int.end(), "INT2STR TF@%r TF@%p1"),
              of_int.end());
    ast_release_all();

    // () of Unit is "()"
    Lines of_unit =
        Eval(Member(Typed(Ident("()"), TY_UNIT), "toString", TY_STRING));
    ASSERT_FALSE(of_unit.empty());
    EXPECT_EQ(of_unit.front(), "PUSHS nil@nil");
    EXPECT_NE(std::find(of_unit.begin(), of_unit.end(), "MOVE TF@%r string@()"),
              of_unit.end());
}

TEST_F(MemberTest, ChainedMembersUseTheResultOfTheInnerOne)
{
    // d.floor.toInt: the floor result is the receiver of toInt
    Node* floor = Member(Typed(Ident("d"), TY_DOUBLE), "floor", TY_DOUBLE);
    Lines body = Eval(Member(floor, "toInt", TY_INT));
    EXPECT_EQ(std::count(body.begin(), body.end(), "CREATEFRAME"), 2);
    auto first_push = std::find(body.begin(), body.end(), "PUSHS TF@%r");
    ASSERT_NE(first_push, body.end());
    EXPECT_EQ(*(first_push + 1), "CREATEFRAME");
    EXPECT_EQ(body.back(), "PUSHS TF@%r");
}

TEST_F(MemberTest, ReceiverWithACallIsEvaluatedBeforeTheMemberFrame)
{
    // strLength("ab").toString: the call fills TF of its own first
    Node* call = Typed(Call("strLength", {{String("ab")}}), TY_INT);
    Lines body = Eval(Member(call, "toString", TY_STRING));
    auto strlen = std::find(body.begin(), body.end(), "STRLEN TF@%r TF@%p1");
    auto pop = std::find(body.begin(), body.end(), "POPS TF@%p1");
    ASSERT_NE(strlen, body.end());
    ASSERT_NE(pop, body.end());
    EXPECT_LT(strlen - body.begin(), pop - body.begin());
}

TEST_F(MemberTest, MemberAsStatementLeavesNothingOnTheStack)
{
    Node* member = Member(Typed(Ident("s"), TY_STRING), "length", TY_INT);
    Output out = Generate(Program(
        {Main("run", Block({Var("s", String("abc")), ExprStmt(member)}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.Count("STRLEN TF@%r TF@%p1"), 1u);
    EXPECT_EQ(out.Count("PUSHS TF@%r"), 0u);
}

TEST_F(MemberTest, UnknownMemberIsAnInternalError)
{
    // semantic analysis rejects "abc".floor, so it never gets here
    Node* bad = Member(Typed(Ident("s"), TY_STRING), "floor", TY_DOUBLE);
    Output out = Generate(Program(
        {Main("run", Block({Var("s", String("abc")), Var("r", bad)}))}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
