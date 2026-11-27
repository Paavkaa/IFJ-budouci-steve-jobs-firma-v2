// Tests for integer division rounding toward zero (#58).
//
// ic26int is not available to the tests, so the generated division is run on
// a minimal interpreter of just the instructions it uses.
#include "codegen_test_util.h"

#include <cstdlib>
#include <map>

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

// A value of the data stack or a GF variable: int or bool
struct Value
{
    bool is_bool;
    int64_t num;

    bool operator==(const Value& other) const
    {
        return is_bool == other.is_bool && num == other.num;
    }
};

// How IDIV rounds: toward minus infinity as Spec 7.4.3, p.22 says, or toward
// zero as the reference interpreter ic26int actually does (#169)
enum class IdivRounding
{
    Floor,
    TowardZero,
};

// Runs straight-line code with forward jumps: PUSHS, POPS, IDIV, ADD, MULS,
// SUBS, LTS, JUMPIFEQS and LABEL on int@ and bool@ constants and GF
// variables. Returns the value left on the data stack.
class MiniInterpreter
{
  public:
    explicit MiniInterpreter(IdivRounding rounding) : rounding_(rounding)
    {
    }

    Value Run(const Lines& code)
    {
        for (size_t pc = 0; pc < code.size(); pc++)
        {
            std::istringstream in(code[pc]);
            std::string op, a, b, c;
            in >> op >> a >> b >> c;
            if (op == "PUSHS")
            {
                stack_.push_back(Symb(a));
            }
            else if (op == "POPS")
            {
                gf_[a] = Pop();
            }
            else if (op == "IDIV")
            {
                int64_t lhs = Symb(b).num;
                int64_t rhs = Symb(c).num;
                // C++ division itself truncates toward zero
                gf_[a] =
                    Int(rounding_ == IdivRounding::Floor ? FloorDiv(lhs, rhs)
                                                         : lhs / rhs);
            }
            else if (op == "ADD")
            {
                gf_[a] = Int(Symb(b).num + Symb(c).num);
            }
            else if (op == "MULS")
            {
                Value rhs = Pop();
                Value lhs = Pop();
                stack_.push_back(Int(lhs.num * rhs.num));
            }
            else if (op == "SUBS")
            {
                Value rhs = Pop();
                Value lhs = Pop();
                stack_.push_back(Int(lhs.num - rhs.num));
            }
            else if (op == "LTS")
            {
                Value rhs = Pop();
                Value lhs = Pop();
                stack_.push_back(Value{true, lhs.num < rhs.num});
            }
            else if (op == "JUMPIFEQS")
            {
                Value rhs = Pop();
                Value lhs = Pop();
                if (lhs == rhs)
                {
                    pc = Label(code, a, pc);
                }
            }
            else if (op != "LABEL")
            {
                ADD_FAILURE() << "unexpected instruction: " << code[pc];
            }
        }
        EXPECT_EQ(stack_.size(), 1u);
        return stack_.empty() ? Int(0) : stack_.back();
    }

  private:
    static Value Int(int64_t num)
    {
        return Value{false, num};
    }

    // IDIV rounds toward minus infinity (Spec 7.4.3, p.22)
    static int64_t FloorDiv(int64_t a, int64_t b)
    {
        int64_t q = a / b;
        return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
    }

    static size_t Label(const Lines& code, const std::string& name, size_t from)
    {
        for (size_t i = from; i < code.size(); i++)
        {
            if (code[i] == "LABEL " + name)
            {
                return i;
            }
        }
        ADD_FAILURE() << "missing label " << name;
        return code.size();
    }

    Value Symb(const std::string& symb)
    {
        if (symb.rfind("int@", 0) == 0)
        {
            return Int(std::strtoll(symb.c_str() + 4, nullptr, 10));
        }
        if (symb.rfind("bool@", 0) == 0)
        {
            return Value{true, symb == "bool@true"};
        }
        return gf_.at(symb);
    }

    Value Pop()
    {
        if (stack_.empty())
        {
            ADD_FAILURE() << "pop from an empty data stack";
            return Int(0);
        }
        Value top = stack_.back();
        stack_.pop_back();
        return top;
    }

    IdivRounding rounding_;
    std::vector<Value> stack_;
    std::map<std::string, Value> gf_;
};

class IntDivTest : public CodegenTest
{
  protected:
    // Generates `var r = lhs / rhs` on Int literals and returns the code that
    // computes the value, i.e. everything before the final POPS into r.
    static Lines Divide(int64_t lhs, int64_t rhs)
    {
        Node* div = Bin(TOKEN_DIV, Int(lhs), Int(rhs));
        div->type = TY_INT;
        Output out = Generate(Program({Main("run", Block({Var("r", div)}))}));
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

    static int64_t Run(int64_t lhs, int64_t rhs,
                       IdivRounding rounding = IdivRounding::Floor)
    {
        return MiniInterpreter(rounding).Run(Divide(lhs, rhs)).num;
    }
};

// The correction must not depend on how IDIV rounds (#169), so the results
// are checked under both
const IdivRounding kRoundings[] = {IdivRounding::Floor,
                                   IdivRounding::TowardZero};

/*
 * AI coworked, refactor, tested:
 *   prompt: issue #58, "Emit integer division rounding toward zero"
 */
TEST_F(IntDivTest, RoundsTowardZeroForEverySignCombination)
{
    for (IdivRounding rounding : kRoundings)
    {
        SCOPED_TRACE(rounding == IdivRounding::Floor ? "floor" : "toward 0");
        // The four cases of #58; a floor IDIV alone gives -4 for the first
        // two
        EXPECT_EQ(Run(-7, 2, rounding), -3);
        EXPECT_EQ(Run(7, -2, rounding), -3);
        EXPECT_EQ(Run(7, 2, rounding), 3);
        EXPECT_EQ(Run(-7, -2, rounding), 3);
    }
}

// A quotient that truncates to zero: the old correction made -1 / 3 into 1
// under the ic26int IDIV (#169)
TEST_F(IntDivTest, QuotientTruncatedToZeroStaysZero)
{
    for (IdivRounding rounding : kRoundings)
    {
        SCOPED_TRACE(rounding == IdivRounding::Floor ? "floor" : "toward 0");
        EXPECT_EQ(Run(-1, 3, rounding), 0);
        EXPECT_EQ(Run(1, -3, rounding), 0);
        EXPECT_EQ(Run(1, 3, rounding), 0);
    }
}

/*
 * AI coworked, refactor, tested:
 *   prompt: issue #58, "Emit integer division rounding toward zero"
 */
TEST_F(IntDivTest, ExactDivisionIsLeftAlone)
{
    for (IdivRounding rounding : kRoundings)
    {
        SCOPED_TRACE(rounding == IdivRounding::Floor ? "floor" : "toward 0");
        EXPECT_EQ(Run(-8, 2, rounding), -4);
        EXPECT_EQ(Run(8, -2, rounding), -4);
        EXPECT_EQ(Run(6, -2, rounding), -3);
        EXPECT_EQ(Run(0, -5, rounding), 0);
    }
}

/*
 * AI coworked, refactor, tested:
 *   prompt: issue #58, "Emit integer division rounding toward zero"
 */
TEST_F(IntDivTest, ResultIsTheOnlyValueLeftOnTheStack)
{
    Lines code = Divide(-7, 2);
    ASSERT_FALSE(code.empty());
    EXPECT_EQ(code.back(), "PUSHS GF@%tmp");
}

/*
 * AI coworked, refactor, tested:
 *   prompt: issue #58, "Emit integer division rounding toward zero"
 */
TEST_F(IntDivTest, EveryDivisionHasLabelsOfItsOwn)
{
    Node* first = Bin(TOKEN_DIV, Int(7), Int(2));
    first->type = TY_INT;
    Node* second = Bin(TOKEN_DIV, first, Int(2));
    second->type = TY_INT;
    Output out = Generate(Program({Main("run", Block({Var("r", second)}))}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.Count("LABEL %idiv1_end"), 1u);
    EXPECT_EQ(out.Count("LABEL %idiv2_end"), 1u);
}

} // namespace
