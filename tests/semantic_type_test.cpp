/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

// Expressions, calls, conversion nodes and return values
// (#45, #48, #49, #75).
#include "semantic_test_util.h"

using namespace sem;

namespace
{
class Expr : public SemanticTest
{
};
class Call_ : public SemanticTest
{
};
class Ret : public SemanticTest
{
};

Node* True()
{
    return Bin(TOKEN_LT, Int(1), Int(2));
}

// Puts expr into the body of def f(): <type>, so a mismatch of the expression
// itself is what the test observes.
Node* InFunc(Type ret_type, Node* expr)
{
    return ProgramWithMain({Func("f", ret_type, expr)});
}

// def f(): Unit = <stmts>, plus the @main the program needs
Node* InUnitFunc(Node* body)
{
    return ProgramWithMain({Func("f", TY_UNIT, body)});
}
} // namespace

// --- arithmetic and comparison (#48a, Spec 3, p.8) ---

TEST_F(Expr, IntArithmeticStaysInt)
{
    Node* sum = Bin(TOKEN_PLUS, Int(1), Int(2));
    ASSERT_EQ(Analyze(InFunc(TY_INT, sum)), 0);
    EXPECT_EQ(sum->type, TY_INT);
    EXPECT_EQ(sum->bin_op.lhs->kind, N_INT_LIT);
    EXPECT_EQ(sum->bin_op.rhs->kind, N_INT_LIT);
}

// One Double operand widens the other one (#49)
TEST_F(Expr, AMixedSumWidensTheIntOperand)
{
    Node* sum = Bin(TOKEN_PLUS, Int(1), Dbl(2.0));
    ASSERT_EQ(Analyze(InFunc(TY_DOUBLE, sum)), 0);
    EXPECT_EQ(sum->type, TY_DOUBLE);
    ASSERT_EQ(sum->bin_op.lhs->kind, N_CAST);
    EXPECT_EQ(sum->bin_op.lhs->cast.from, TY_INT);
    EXPECT_EQ(sum->bin_op.lhs->cast.to, TY_DOUBLE);
    EXPECT_EQ(sum->bin_op.rhs->kind, N_DOUBLE_LIT);
}

// 5 / 2 is integer division, so the operands must not be widened first -
// the result type is decided before any conversion goes in (#49)
TEST_F(Expr, IntDivisionKeepsIntOperands)
{
    Node* div = Bin(TOKEN_DIV, Int(5), Int(2));
    ASSERT_EQ(Analyze(InFunc(TY_INT, div)), 0);
    EXPECT_EQ(div->type, TY_INT);
    EXPECT_EQ(div->bin_op.lhs->kind, N_INT_LIT);
}

TEST_F(Expr, DivisionByADoubleIsFractional)
{
    Node* div = Bin(TOKEN_DIV, Int(5), Dbl(2.0));
    ASSERT_EQ(Analyze(InFunc(TY_DOUBLE, div)), 0);
    EXPECT_EQ(div->type, TY_DOUBLE);
    EXPECT_EQ(div->bin_op.lhs->kind, N_CAST);
}

// val x: Double = 1 + 2 adds two Ints and converts the result, it does not
// turn the addition into a fractional one (#49)
TEST_F(Expr, AnAnnotationConvertsTheResultNotTheOperands)
{
    Node* sum = Bin(TOKEN_PLUS, Int(1), Int(2));
    Node* def = ValOf("x", TY_DOUBLE, sum);
    ASSERT_EQ(Analyze(InUnitFunc(Block({def, Unit()}))), 0);
    EXPECT_EQ(sum->type, TY_INT);
    ASSERT_EQ(def->var_def.init->kind, N_CAST);
    EXPECT_EQ(def->var_def.init->cast.operand, sum);
}

TEST_F(Expr, StringPlusStringConcatenates)
{
    Node* concat = Bin(TOKEN_PLUS, Str("a"), Str("b"));
    ASSERT_EQ(Analyze(InFunc(TY_STRING, concat)), 0);
    EXPECT_EQ(concat->type, TY_STRING);
}

// There is no automatic conversion to String (Spec 3, p.8)
TEST_F(Expr, StringPlusIntIsSix)
{
    EXPECT_EQ(Analyze(InFunc(TY_STRING, Bin(TOKEN_PLUS, Str("a"), Int(1)))), 6);
}

TEST_F(Expr, StringMinusStringIsSix)
{
    EXPECT_EQ(Analyze(InFunc(TY_STRING, Bin(TOKEN_MINUS, Str("a"), Str("b")))),
              6);
}

TEST_F(Expr, UnaryMinusKeepsTheType)
{
    Node* neg = Un(TOKEN_MINUS, Dbl(1.5));
    ASSERT_EQ(Analyze(InFunc(TY_DOUBLE, neg)), 0);
    EXPECT_EQ(neg->type, TY_DOUBLE);
}

TEST_F(Expr, UnaryMinusOnAStringIsSix)
{
    EXPECT_EQ(Analyze(InFunc(TY_STRING, Un(TOKEN_MINUS, Str("a")))), 6);
}

TEST_F(Expr, ComparisonOfMixedNumbersWidensAndGivesBoolean)
{
    Node* less = Bin(TOKEN_LT, Int(1), Dbl(2.0));
    Node* def = Val("b", less);
    ASSERT_EQ(Analyze(InUnitFunc(Block({def, Unit()}))), 0);
    EXPECT_EQ(less->type, TY_BOOL);
    EXPECT_EQ(less->bin_op.lhs->kind, N_CAST);
}

TEST_F(Expr, ComparisonOfStringsIsLexicographic)
{
    Node* less = Bin(TOKEN_LT, Str("a"), Str("b"));
    ASSERT_EQ(Analyze(InUnitFunc(Block({Val("b", less), Unit()}))), 0);
    EXPECT_EQ(less->type, TY_BOOL);
}

TEST_F(Expr, ComparisonOfAStringAndAnIntIsSix)
{
    Node* program =
        InUnitFunc(Block({Val("b", Bin(TOKEN_LT, Str("a"), Int(1))), Unit()}));
    EXPECT_EQ(Analyze(program), 6);
}

TEST_F(Expr, EqualityOfDifferentTypesIsSix)
{
    Node* program =
        InUnitFunc(Block({Val("b", Bin(TOKEN_EQ, Str("a"), Int(1))), Unit()}));
    EXPECT_EQ(Analyze(program), 6);
}

// With BOOLTHEN truth values compare with == (Spec 5.2, p.10)
TEST_F(Expr, EqualityOfBooleansIsFine)
{
    Node* eq = Bin(TOKEN_EQ, Bool(true), Bool(false));
    ASSERT_EQ(Analyze(InUnitFunc(Block({Val("b", eq), Unit()}))), 0);
    EXPECT_EQ(eq->type, TY_BOOL);
}

TEST_F(Expr, LogicalOperatorsNeedBooleans)
{
    EXPECT_EQ(Analyze(InUnitFunc(Block(
                  {If(Bin(TOKEN_AND, Int(1), Bool(true)), Block({Unit()}))}))),
              6);
}

// --- if as an expression (CONTROL, Spec 5.3, p.11) ---

TEST_F(Expr, IfExpressionTakesTheTypeOfItsBranches)
{
    Node* expr = IfExpr(True(), Int(1), Int(2));
    ASSERT_EQ(Analyze(InFunc(TY_INT, expr)), 0);
    EXPECT_EQ(expr->type, TY_INT);
}

TEST_F(Expr, IfExpressionWidensOneBranch)
{
    Node* expr = IfExpr(True(), Int(1), Dbl(2.0));
    ASSERT_EQ(Analyze(InFunc(TY_DOUBLE, expr)), 0);
    EXPECT_EQ(expr->type, TY_DOUBLE);
    EXPECT_EQ(expr->if_expr.then_body->kind, N_CAST);
}

TEST_F(Expr, IfExpressionWithUnrelatedBranchesIsSix)
{
    EXPECT_EQ(Analyze(InFunc(TY_INT, IfExpr(True(), Int(1), Str("a")))), 6);
}

TEST_F(Expr, IfExpressionWithoutElseIsSix)
{
    Node* expr = IfExpr(True(), Int(1), nullptr);
    EXPECT_EQ(Analyze(InFunc(TY_INT, expr)), 6);
}

TEST_F(Expr, IfExpressionBranchesMayBeBlocks)
{
    Node* expr = IfExpr(True(), Block({Val("y", Int(1)), ExprStmt(Ident("y"))}),
                        Block({Int(2)}));
    ASSERT_EQ(Analyze(InFunc(TY_INT, expr)), 0);
    EXPECT_EQ(expr->type, TY_INT);
}

// --- built-in functions (#45, Spec 4, p.8) ---

TEST_F(Call_, StrLengthOfAnIntIsFive)
{
    EXPECT_EQ(Analyze(InFunc(TY_INT, Call("strLength", {{Int(5)}}))), 5);
}

TEST_F(Call_, StrLengthOfTwoArgumentsIsFive)
{
    EXPECT_EQ(
        Analyze(InFunc(TY_INT, Call("strLength", {{Str("a"), Str("b")}}))), 5);
}

TEST_F(Call_, SubStrOfStringIntIntIsFine)
{
    Node* call = Call("subStr", {{Str("a"), Int(0), Int(1)}});
    ASSERT_EQ(Analyze(InFunc(TY_STRING, call)), 0);
    EXPECT_EQ(call->type, TY_STRING);
}

TEST_F(Call_, ToStrTakesAnyType)
{
    Node* call = Call("toStr", {{Dbl(1.5)}});
    ASSERT_EQ(Analyze(InFunc(TY_STRING, call)), 0);
    EXPECT_EQ(call->type, TY_STRING);
}

// Any does not mean "do not check": the argument expression is still typed,
// and a bad one is 6, not 5 (#45)
TEST_F(Call_, ABrokenArgumentOfPrintIsSix)
{
    Node* program = InUnitFunc(
        Block({CallStmt("print", {{Bin(TOKEN_PLUS, Str("a"), Int(1))}})}));
    EXPECT_EQ(Analyze(program), 6);
}

// An Int argument for a Double parameter is widened (Spec 1.3, p.4)
TEST_F(Call_, AnIntArgumentForADoubleParameterIsWidened)
{
    Node* call = Call("toInt", {{Int(5)}});
    ASSERT_EQ(Analyze(InFunc(TY_INT, call)), 0);
    ASSERT_NE(call->call.arg_lists.head, nullptr);
    Node* arg = call->call.arg_lists.head->arg_list.args.head;
    ASSERT_NE(arg, nullptr);
    EXPECT_EQ(arg->kind, N_CAST);
    EXPECT_EQ(arg->cast.to, TY_DOUBLE);
}

TEST_F(Call_, ADoubleArgumentForAnIntParameterIsFive)
{
    EXPECT_EQ(Analyze(InFunc(TY_STRING, Call("chr", {{Dbl(1.0)}}))), 5);
}

TEST_F(Call_, ReadIntTakesNoArgument)
{
    EXPECT_EQ(Analyze(InFunc(TY_INT, Call("readInt", {{Int(1)}}))), 5);
    EXPECT_EQ(Analyze(InFunc(TY_INT, Call("readInt"))), 0);
}

// --- user functions and parameter lists (#45, Spec 5.10, p.17) ---

TEST_F(Call_, AllArgumentListsMustBeGiven)
{
    Node* add = Func(
        "add", TY_INT,
        Bin(TOKEN_PLUS, Ident("a"), Bin(TOKEN_PLUS, Ident("b"), Ident("c"))),
        {{Param("a", TY_INT)}, {Param("b", TY_INT)}, {Param("c", TY_INT)}});
    Node* program = ProgramWithMain(
        {add, Func("g", TY_INT, Call("add", {{Int(1)}, {Int(2)}}))});
    EXPECT_EQ(Analyze(program), 5);
}

TEST_F(Call_, TheRightNumberOfArgumentListsIsFine)
{
    Node* add = Func("add", TY_INT, Bin(TOKEN_PLUS, Ident("a"), Ident("b")),
                     {{Param("a", TY_INT)}, {Param("b", TY_INT)}});
    Node* call = Call("add", {{Int(1)}, {Int(2)}});
    ASSERT_EQ(Analyze(ProgramWithMain({add, Func("g", TY_INT, call)})), 0);
    EXPECT_EQ(call->type, TY_INT);
}

TEST_F(Call_, AnEmptyArgumentListCannotBeLeftOut)
{
    Node* offset = Func("offset", TY_INT, Bin(TOKEN_PLUS, Ident("v"), Int(1)),
                        {{}, {Param("v", TY_INT)}});
    Node* program = ProgramWithMain(
        {offset, Func("g", TY_INT, Call("offset", {{Int(1)}}))});
    EXPECT_EQ(Analyze(program), 5);
}

TEST_F(Call_, AWrongArgumentTypeIsFive)
{
    Node* f = Func("f", TY_INT, Ident("a"), {{Param("a", TY_INT)}});
    Node* program =
        ProgramWithMain({f, Func("g", TY_INT, Call("f", {{Str("a")}}))});
    EXPECT_EQ(Analyze(program), 5);
}

// def answer: Int = 42 is called as answer, def answer(): Int as answer();
// mixing the two up is 5 (PARAMLISTS, Spec 5.10, p.17)
TEST_F(Call_, AParameterlessFunctionIsCalledByItsNameAlone)
{
    Node* answer = Func("answer", TY_INT, Int(42), {});
    Node* use = Ident("answer");
    ASSERT_EQ(Analyze(ProgramWithMain({answer, Func("g", TY_INT, use)})), 0);
    // the name was a call all along, so the node says so now
    EXPECT_EQ(use->kind, N_CALL);
    EXPECT_EQ(use->type, TY_INT);
}

TEST_F(Call_, CallingAParameterlessFunctionWithParenthesesIsFive)
{
    Node* answer = Func("answer", TY_INT, Int(42), {});
    Node* program =
        ProgramWithMain({answer, Func("g", TY_INT, Call("answer"))});
    EXPECT_EQ(Analyze(program), 5);
}

TEST_F(Call_, CallingAnEmptyListFunctionWithoutParenthesesIsFive)
{
    Node* answer = Func("answer", TY_INT, Int(42));
    Node* program =
        ProgramWithMain({answer, Func("g", TY_INT, Ident("answer"))});
    EXPECT_EQ(Analyze(program), 5);
}

TEST_F(Call_, AVariableShadowsAFunctionOfTheSameName)
{
    Node* answer = Func("answer", TY_INT, Int(42), {});
    Node* use = Ident("answer");
    Node* g =
        Func("g", TY_STRING, Block({Val("answer", Str("a")), ExprStmt(use)}));
    ASSERT_EQ(Analyze(ProgramWithMain({answer, g})), 0);
    EXPECT_EQ(use->kind, N_IDENT);
    EXPECT_EQ(use->type, TY_STRING);
}

// --- value members and extension methods (VALMEM, EXTKW) ---

TEST_F(Call_, LengthOfAStringIsInt)
{
    Node* member = Member(Str("abc"), "length");
    ASSERT_EQ(Analyze(InFunc(TY_INT, member)), 0);
    EXPECT_EQ(member->type, TY_INT);
}

TEST_F(Call_, ValueMembersChain)
{
    Node* member = Member(Member(Dbl(1.5), "floor"), "toInt");
    ASSERT_EQ(Analyze(InFunc(TY_INT, member)), 0);
    EXPECT_EQ(member->type, TY_INT);
}

TEST_F(Call_, ToStringWorksOnAnyValue)
{
    Node* member = Member(Int(1), "toString");
    ASSERT_EQ(Analyze(InFunc(TY_STRING, member)), 0);
    EXPECT_EQ(member->type, TY_STRING);
}

// A member the receiver type does not have is an undefined function of that
// type, so 3 (#190)
/*
 * AI refactor:
 *   prompt: issue #190, "Report an unknown member with error 3 or 6 instead of
 *   5"
 */
TEST_F(Call_, AMemberOnAWrongReceiverTypeIsThree)
{
    EXPECT_EQ(Analyze(InFunc(TY_INT, Member(Int(5), "length"))), 3);
}

/*
 * AI coworked, refactor, tested:
 *   prompt: issue #190, "Report an unknown member with error 3 or 6 instead of
 *   5"
 */
TEST_F(Call_, AnUnknownMemberIsThree)
{
    EXPECT_EQ(Analyze(InFunc(TY_INT, Member(Str("abc"), "size"))), 3);
}

// Value members are written without an empty argument list (Spec 5.4, p.12),
// so "abc".length() looks for a method length, which String does not have
/*
 * AI refactor:
 *   prompt: issue #190, "Report an unknown member with error 3 or 6 instead of
 *   5"
 */
TEST_F(Call_, AValueMemberWithParenthesesIsThree)
{
    EXPECT_EQ(Analyze(InFunc(TY_INT, Member(Str("abc"), "length", {{}}))), 3);
}

TEST_F(Call_, AParameterlessMethodIsCalledWithoutParentheses)
{
    Node* use = Member(Int(3), "twice");
    Node* program = ProgramWithMain({
        Extension(Param("value", TY_INT),
                  {Method("twice", TY_INT,
                          Bin(TOKEN_MUL, Ident("value"), Int(2)), {})}),
        Func("g", TY_INT, use),
    });
    ASSERT_EQ(Analyze(program), 0);
    EXPECT_EQ(use->type, TY_INT);
}

TEST_F(Call_, AMethodWithAnEmptyListNeedsParentheses)
{
    Node* program = ProgramWithMain({
        Extension(Param("value", TY_INT),
                  {Method("foo", TY_STRING, Str("foo"))}),
        Func("g", TY_STRING, Member(Int(3), "foo")),
    });
    EXPECT_EQ(Analyze(program), 5);
}

TEST_F(Call_, AMethodArgumentIsCheckedLikeAnyOther)
{
    Node* method =
        Method("plus", TY_INT, Bin(TOKEN_PLUS, Ident("value"), Ident("other")),
               {{Param("other", TY_INT)}});
    Node* program = ProgramWithMain({
        Extension(Param("value", TY_INT), {method}),
        Func("g", TY_INT, Member(Int(3), "plus", {{Str("a")}})),
    });
    EXPECT_EQ(Analyze(program), 5);
}

/*
 * AI refactor:
 *   prompt: issue #190, "Report an unknown member with error 3 or 6 instead of
 *   5"
 */
TEST_F(Call_, AMethodOfAnotherReceiverTypeIsNotFound)
{
    Node* program = ProgramWithMain({
        Extension(Param("value", TY_INT),
                  {Method("twice", TY_INT, Int(1), {})}),
        Func("g", TY_INT, Member(Str("a"), "twice")),
    });
    EXPECT_EQ(Analyze(program), 3);
}

// --- the result of a body (#48b, Spec 2.3, p.6, rule 2) ---

TEST_F(Ret, ABodyEndingWithAnAssignmentResultsInUnit)
{
    Node* call = Call("f");
    Node* f = FuncInfer("f", Block({Var("x", Int(1)), Assign("x", Int(2))}));
    ASSERT_EQ(Analyze(ProgramWithMain(
                  {f, Func("g", TY_UNIT, Block({ExprStmt(call)}))})),
              0);
    EXPECT_EQ(call->type, TY_UNIT);
}

TEST_F(Ret, ABodyEndingWithALoopResultsInUnit)
{
    Node* call = Call("f");
    Node* f = FuncInfer("f", Block({While(True(), Block({Int(1)}))}));
    ASSERT_EQ(Analyze(ProgramWithMain(
                  {f, Func("g", TY_UNIT, Block({ExprStmt(call)}))})),
              0);
    EXPECT_EQ(call->type, TY_UNIT);
}

TEST_F(Ret, ABodyEndingWithAVariableDefinitionResultsInUnit)
{
    Node* call = Call("f");
    Node* f = FuncInfer("f", Block({Val("x", Int(1))}));
    ASSERT_EQ(Analyze(ProgramWithMain(
                  {f, Func("g", TY_UNIT, Block({ExprStmt(call)}))})),
              0);
    EXPECT_EQ(call->type, TY_UNIT);
}

TEST_F(Ret, ABodyEndingWithAnExpressionResultsInItsType)
{
    Node* call = Call("f");
    Node* f = FuncInfer("f", Block({Val("x", Str("a")), ExprStmt(Ident("x"))}));
    ASSERT_EQ(Analyze(ProgramWithMain(
                  {f, Func("g", TY_UNIT, Block({ExprStmt(call)}))})),
              0);
    EXPECT_EQ(call->type, TY_STRING);
}

TEST_F(Ret, AnInferredResultIsCheckedAgainstItsUse)
{
    Node* f = FuncInfer("f", Block({Val("x", Str("a")), ExprStmt(Ident("x"))}));
    Node* program = ProgramWithMain(
        {f,
         Func("g", TY_UNIT, Block({ValOf("y", TY_INT, Call("f")), Unit()}))});
    EXPECT_EQ(Analyze(program), 6);
}

// --- return (#48c, Spec 2.3, p.6) ---

// Rule 4: in a function with an explicit Unit return type the value is
// evaluated and thrown away, return included
TEST_F(Ret, ReturnWithAValueInAUnitFunctionIsFine)
{
    EXPECT_EQ(Analyze(InUnitFunc(Block({Return(Int(5))}))), 0);
}

// A bare return is allowed only there, otherwise it is a return that is not
// permitted, i.e. 10 (Spec 6, p.18)
TEST_F(Ret, ABareReturnInAUnitFunctionIsFine)
{
    EXPECT_EQ(Analyze(InUnitFunc(Block({Return()}))), 0);
}

TEST_F(Ret, ABareReturnInAnIntFunctionIsTen)
{
    EXPECT_EQ(Analyze(ProgramWithMain({Func("f", TY_INT, Block({Return()}))})),
              10);
}

TEST_F(Ret, ABareReturnWithoutAnAnnotationIsTen)
{
    EXPECT_EQ(Analyze(ProgramWithMain({FuncInfer("f", Block({Return()}))})),
              10);
}

// A return type annotation is mandatory as soon as the body contains return
TEST_F(Ret, ReturnWithoutAnAnnotationIsSix)
{
    EXPECT_EQ(
        Analyze(ProgramWithMain({FuncInfer("f", Block({Return(Int(5))}))})), 6);
}

TEST_F(Ret, ReturningAnIncompatibleValueIsSix)
{
    Node* program =
        ProgramWithMain({Func("f", TY_INT, Block({Return(Str("a"))}))});
    EXPECT_EQ(Analyze(program), 6);
}

TEST_F(Ret, AReturnedIntIsWidenedToDouble)
{
    Node* ret = Return(Int(5));
    ASSERT_EQ(Analyze(ProgramWithMain({Func("f", TY_DOUBLE, Block({ret}))})),
              0);
    ASSERT_EQ(ret->return_stmt.value->kind, N_CAST);
    EXPECT_EQ(ret->return_stmt.value->cast.to, TY_DOUBLE);
}

TEST_F(Ret, AReturnFromANestedBranchIsFine)
{
    Node* program = ProgramWithMain(
        {Func("f", TY_INT,
              Block({If(True(), Block({Return(Int(1))}), Block({Unit()})),
                     Int(2)}))});
    EXPECT_EQ(Analyze(program), 0);
}

// --- a body ending with if (#48c, rule 3) ---

// With CONTROL an if with else is an expression, so its branches give the
// result (Spec 5.3, p.11, #189)
/*
 * AI refactor:
 *   prompt: issue #189, "Accept an if with else as the result of a function
 *   body"
 */
TEST_F(Ret, AnIntBodyEndingWithAnIfWithIntBranchesIsFine)
{
    Node* program = ProgramWithMain({Func(
        "f", TY_INT, Block({If(True(), Block({Int(1)}), Block({Int(2)}))}))});
    EXPECT_EQ(Analyze(program), 0);
}

/*
 * AI coworked, refactor, tested:
 *   prompt: issue #189, "Accept an if with else as the result of a function
 *   body"
 */
TEST_F(Ret, BranchesOfDifferentTypesAtTheEndOfABodyAreSix)
{
    Node* program = ProgramWithMain({Func(
        "f", TY_INT, Block({If(True(), Block({Int(1)}), Block({Str("a")}))}))});
    EXPECT_EQ(Analyze(program), 6);
}

/*
 * AI coworked, refactor, tested:
 *   prompt: issue #189, "Accept an if with else as the result of a function
 *   body"
 */
TEST_F(Ret, BranchesOfAnotherTypeThanTheReturnTypeAreSix)
{
    Node* program = ProgramWithMain(
        {Func("f", TY_INT,
              Block({If(True(), Block({Str("a")}), Block({Str("b")}))}))});
    EXPECT_EQ(Analyze(program), 6);
}

// An Int branch of a Double function gets the conversion
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #189, "Accept an if with else as the result of a function
 *   body"
 */
TEST_F(Ret, AnIntBranchAtTheEndOfADoubleBodyIsConverted)
{
    Node* then_body = Block({Int(1)});
    Node* program = ProgramWithMain({Func(
        "f", TY_DOUBLE, Block({If(True(), then_body, Block({Dbl(2.5)}))}))});
    ASSERT_EQ(Analyze(program), 0);
    const Node* last = then_body->block.stmts.tail;
    ASSERT_EQ(last->kind, N_EXPR_STMT);
    ASSERT_EQ(last->expr_stmt.expr->kind, N_CAST);
    EXPECT_EQ(last->expr_stmt.expr->cast.to, TY_DOUBLE);
}

TEST_F(Ret, AnIntBodyEndingWithIfThatReturnsEverywhereIsFine)
{
    Node* program =
        ProgramWithMain({Func("f", TY_INT,
                              Block({If(True(), Block({Return(Int(1))}),
                                        Block({Return(Int(2))}))}))});
    EXPECT_EQ(Analyze(program), 0);
}

// A nested if is judged by the same rule, recursively
TEST_F(Ret, ANestedIfThatReturnsEverywhereIsFine)
{
    Node* inner = If(True(), Block({Return(Int(1))}), Block({Return(Int(2))}));
    Node* program = ProgramWithMain(
        {Func("f", TY_INT,
              Block({If(True(), Block({inner}), Block({Return(Int(3))}))}))});
    EXPECT_EQ(Analyze(program), 0);
}

// A branch ending with a return gives no value, the other one does
/*
 * AI refactor:
 *   prompt: issue #189, "Accept an if with else as the result of a function
 *   body"
 */
TEST_F(Ret, ANestedIfWithAValueWhereItDoesNotReturnIsFine)
{
    Node* inner = If(True(), Block({Return(Int(1))}), Block({Int(2)}));
    Node* program = ProgramWithMain(
        {Func("f", TY_INT,
              Block({If(True(), Block({inner}), Block({Return(Int(3))}))}))});
    EXPECT_EQ(Analyze(program), 0);
}

/*
 * AI coworked, refactor, tested:
 *   prompt: issue #189, "Accept an if with else as the result of a function
 *   body"
 */
TEST_F(Ret, ANestedIfWithAValueOfAnotherTypeIsSix)
{
    Node* inner = If(True(), Block({Return(Int(1))}), Block({Str("x")}));
    Node* program = ProgramWithMain(
        {Func("f", TY_INT,
              Block({If(True(), Block({inner}), Block({Return(Int(3))}))}))});
    EXPECT_EQ(Analyze(program), 6);
}

// Rule 3, first bullet: an explicit Unit return type allows anything, the
// value is thrown away
TEST_F(Ret, AUnitBodyEndingWithIfIsFine)
{
    Node* program = ProgramWithMain({Func(
        "f", TY_UNIT, Block({If(True(), Block({Int(1)}), Block({Int(2)}))}))});
    EXPECT_EQ(Analyze(program), 0);
}

// Rule 3, third bullet: without an annotation all branch results must be
// Unit, and Unit is what gets inferred
TEST_F(Ret, AnUnannotatedBodyEndingWithUnitBranchesInfersUnit)
{
    Node* call = Call("f");
    Node* f = FuncInfer(
        "f", Block({If(True(), Block({CallStmt("print", {{Str("a")}})}),
                       Block({Unit()}))}));
    ASSERT_EQ(Analyze(ProgramWithMain(
                  {f, Func("g", TY_UNIT, Block({ExprStmt(call)}))})),
              0);
    EXPECT_EQ(call->type, TY_UNIT);
}

/*
 * AI refactor:
 *   prompt: issue #189, "Accept an if with else as the result of a function
 *   body"
 */
TEST_F(Ret, AnUnannotatedBodyEndingWithIntBranchesInfersInt)
{
    Node* call = Call("f");
    Node* f =
        FuncInfer("f", Block({If(True(), Block({Int(1)}), Block({Int(2)}))}));
    ASSERT_EQ(Analyze(ProgramWithMain(
                  {f, Func("g", TY_INT, Block({ExprStmt(call)}))})),
              0);
    EXPECT_EQ(call->type, TY_INT);
}

// Int and Double branches meet in Double, the Int one gets the conversion
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #189, "Accept an if with else as the result of a function
 *   body"
 */
TEST_F(Ret, AnUnannotatedBodyEndingWithIntAndDoubleBranchesInfersDouble)
{
    Node* call = Call("f");
    Node* then_body = Block({Int(1)});
    Node* f = FuncInfer("f", Block({If(True(), then_body, Block({Dbl(0.5)}))}));
    ASSERT_EQ(Analyze(ProgramWithMain(
                  {f, Func("g", TY_DOUBLE, Block({ExprStmt(call)}))})),
              0);
    EXPECT_EQ(call->type, TY_DOUBLE);
    const Node* last = then_body->block.stmts.tail;
    ASSERT_EQ(last->kind, N_EXPR_STMT);
    EXPECT_EQ(last->expr_stmt.expr->kind, N_CAST);
}

// A missing else counts as a branch with () (Spec 2.3, p.6, rule 3)
TEST_F(Ret, AMissingElseCountsAsAUnitBranch)
{
    Node* program = ProgramWithMain(
        {Func("f", TY_INT, Block({If(True(), Block({Return(Int(1))}))}))});
    EXPECT_EQ(Analyze(program), 6);
}

// --- implicit conversion of the result (#49) ---

TEST_F(Ret, AOneLineIntBodyIsWidenedToDouble)
{
    Node* f = Func("f", TY_DOUBLE, Int(1));
    ASSERT_EQ(Analyze(ProgramWithMain({f})), 0);
    ASSERT_EQ(f->func_def.body->kind, N_CAST);
    EXPECT_EQ(f->func_def.body->cast.to, TY_DOUBLE);
}

TEST_F(Ret, TheLastExpressionOfABlockIsWidenedToDouble)
{
    Node* last = ExprStmt(Int(1));
    Node* f = Func("f", TY_DOUBLE, Block({Val("x", Int(0)), last}));
    ASSERT_EQ(Analyze(ProgramWithMain({f})), 0);
    ASSERT_EQ(last->expr_stmt.expr->kind, N_CAST);
    EXPECT_EQ(last->type, TY_DOUBLE);
}

// A trailing call statement gives the value of the block too, so it has to
// be convertible as well
TEST_F(Ret, ATrailingCallStatementIsWidenedToDouble)
{
    Node* last = CallStmt("readInt");
    Node* f = Func("f", TY_DOUBLE, Block({last}));
    ASSERT_EQ(Analyze(ProgramWithMain({f})), 0);
    ASSERT_EQ(last->kind, N_EXPR_STMT);
    ASSERT_EQ(last->expr_stmt.expr->kind, N_CAST);
    EXPECT_EQ(last->expr_stmt.expr->cast.operand->kind, N_CALL);
}

TEST_F(Ret, ADoubleBodyForAnIntFunctionIsSix)
{
    EXPECT_EQ(Analyze(ProgramWithMain({Func("f", TY_INT, Dbl(1.0))})), 6);
}

// codegen takes func_def.ret_type as the final return type and infers nothing
// itself (codegen.c, Calling convention), so an inferred type has to land in
// the definition, not only in the table record
TEST_F(Ret, AnInferredReturnTypeIsWrittenIntoTheDefinition)
{
    Node* f = FuncInfer("f", Block({Val("x", Str("a")), ExprStmt(Ident("x"))}));
    ASSERT_EQ(Analyze(ProgramWithMain({f})), 0);
    EXPECT_EQ(f->func_def.ret_type, TY_STRING);
}

TEST_F(Ret, AnInferredMethodReturnTypeIsWrittenIntoTheDefinition)
{
    Node* method = Method("twice", TY_UNKNOWN,
                          Bin(TOKEN_MUL, Ident("value"), Int(2)), {});
    method->ext_method.has_ret_type = false;
    Node* program =
        ProgramWithMain({Extension(Param("value", TY_INT), {method})});
    ASSERT_EQ(Analyze(program), 0);
    EXPECT_EQ(method->ext_method.ret_type, TY_INT);
}

// The literal () reaches the analysis as N_IDENT named "()" (#153), so it must
// not be looked up as a variable
TEST_F(Ret, TheUnitLiteralIsNotAName)
{
    Node* unit = Unit();
    ASSERT_EQ(Analyze(ProgramWithMain({Func("f", TY_UNIT, unit)})), 0);
    EXPECT_EQ(unit->type, TY_UNIT);
}

// --- Boolean as a full type (#75, BOOLTHEN) ---

TEST_F(Ret, BooleanCanBeStoredPassedAndReturned)
{
    Node* f =
        Func("f", TY_BOOL, Un(TOKEN_NOT, Ident("b")), {{Param("b", TY_BOOL)}});
    Node* program = ProgramWithMain(
        {f, Func("g", TY_UNIT,
                 Block({Val("b", Bool(true)),
                        CallStmt("print", {{Call("f", {{Ident("b")}})}})}))});
    EXPECT_EQ(Analyze(program), 0);
}

TEST_F(Ret, ReadBooleanIsAvailable)
{
    Node* call = Call("readBoolean");
    ASSERT_EQ(Analyze(InUnitFunc(Block({Val("b", call), Unit()}))), 0);
    EXPECT_EQ(call->type, TY_BOOL);
}
