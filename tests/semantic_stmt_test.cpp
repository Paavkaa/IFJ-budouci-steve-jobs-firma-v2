/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

// Identifiers, variable definitions, assignment and control structures
// (#43, #47, #50, #51).
#include "semantic_test_util.h"

using namespace sem;

namespace
{
class Stmt : public SemanticTest
{
};

Node* True()
{
    return Bin(TOKEN_LT, Int(1), Int(2));
}

// def f(): Unit = <body>, plus the @main the program needs
Node* InUnitFunc(Node* body)
{
    return ProgramWithMain({Func("f", TY_UNIT, body)});
}
} // namespace

// --- resolving identifiers (#43, Spec 2.2, p.6) ---

TEST_F(Stmt, AnUndefinedVariableIsThree)
{
    EXPECT_EQ(Analyze(InUnitFunc(Block({CallStmt("print", {{Ident("y")}})}))),
              3);
}

// A variable is visible from its definition on, so the initializer of x does
// not see x yet (Spec 2.2, p.5)
TEST_F(Stmt, ValInitializedFromItsOwnNameIsThree)
{
    EXPECT_EQ(Analyze(InUnitFunc(Block({Val("x", Ident("x")), Unit()}))), 3);
}

// The same definition is legal when an outer x exists: the initializer reads
// the outer one, the new x shadows it only afterwards.
TEST_F(Stmt, ValInitializedFromAnOuterNameOfTheSameNameIsFine)
{
    Node* inner = Val("x", Bin(TOKEN_PLUS, Ident("x"), Int(1)));
    Node* program =
        InUnitFunc(Block({Val("x", Int(5)), If(True(), Block({inner, Unit()}),
                                               Block({Unit()}))}));
    ASSERT_EQ(Analyze(program), 0);
    EXPECT_EQ(inner->type, TY_INT);
}

TEST_F(Stmt, AVariableUsedPastTheEndOfItsBlockIsThree)
{
    Node* program = InUnitFunc(Block({
        If(True(), Block({Val("x", Int(1))}), Block({Unit()})),
        CallStmt("print", {{Ident("x")}}),
    }));
    EXPECT_EQ(Analyze(program), 3);
}

TEST_F(Stmt, AnUndefinedFunctionIsThree)
{
    EXPECT_EQ(Analyze(InUnitFunc(Block({CallStmt("nope")}))), 3);
}

// --- type of a variable (#47, Spec 2.2, p.5) ---

TEST_F(Stmt, TheTypeIsInferredFromTheInitializer)
{
    Node* def = Val("x", Int(5));
    ASSERT_EQ(Analyze(InUnitFunc(Block({def, Unit()}))), 0);
    EXPECT_EQ(def->type, TY_INT);
}

// val x: Double = 5 is a Double holding 5.0, not an Int (#47, criterion 4):
// the annotated type wins and the initializer gets a conversion.
TEST_F(Stmt, AnAnnotationWidensTheInitializer)
{
    Node* def = ValOf("x", TY_DOUBLE, Int(5));
    Node* program = InUnitFunc(Block({def, Unit()}));
    ASSERT_EQ(Analyze(program), 0);
    EXPECT_EQ(def->type, TY_DOUBLE);
    ASSERT_EQ(def->var_def.init->kind, N_CAST);
    EXPECT_EQ(def->var_def.init->cast.from, TY_INT);
    EXPECT_EQ(def->var_def.init->cast.to, TY_DOUBLE);
}

// ... and a later assignment of an Int to that Double is widened as well,
// which is only possible because the record kept the annotated type.
TEST_F(Stmt, AssignmentToAWidenedVariableIsWidenedToo)
{
    Node* assign = Assign("x", Int(7));
    Node* program =
        InUnitFunc(Block({VarOf("x", TY_DOUBLE, Int(5)), assign, Unit()}));
    ASSERT_EQ(Analyze(program), 0);
    ASSERT_EQ(assign->assign.value->kind, N_CAST);
    EXPECT_EQ(assign->assign.value->cast.to, TY_DOUBLE);
}

// There is no implicit narrowing (Spec 1.3, p.4)
TEST_F(Stmt, ADoubleInitializerForAnIntIsSix)
{
    EXPECT_EQ(
        Analyze(InUnitFunc(Block({ValOf("x", TY_INT, Dbl(5.0)), Unit()}))), 6);
}

TEST_F(Stmt, AStringInitializerForAnIntIsSix)
{
    EXPECT_EQ(
        Analyze(InUnitFunc(Block({ValOf("x", TY_INT, Str("a")), Unit()}))), 6);
}

// With BOOLTHEN a truth value is a full type and can be stored (#75)
TEST_F(Stmt, ARelationalInitializerGivesABoolean)
{
    Node* def = Val("b", Bin(TOKEN_LT, Int(1), Int(5)));
    ASSERT_EQ(Analyze(InUnitFunc(Block({def, Unit()}))), 0);
    EXPECT_EQ(def->type, TY_BOOL);
}

TEST_F(Stmt, AUnitCallCanInitializeAVariable)
{
    Node* def = Val("u", Call("print", {{Str("a")}}));
    ASSERT_EQ(Analyze(InUnitFunc(Block({def, Unit()}))), 0);
    EXPECT_EQ(def->type, TY_UNIT);
}

// --- assignment (#50, Spec 2.2, p.5) ---

TEST_F(Stmt, AssignmentToAValIsSeven)
{
    EXPECT_EQ(
        Analyze(InUnitFunc(Block({Val("x", Int(1)), Assign("x", Int(2))}))), 7);
}

TEST_F(Stmt, AssignmentToAVarIsFine)
{
    EXPECT_EQ(
        Analyze(InUnitFunc(Block({Var("x", Int(1)), Assign("x", Int(2))}))), 0);
}

// Parameters behave as non-modifiable local variables (Spec 2.3, p.6), and
// the AST carries no flag for that - the record does (#50, criterion 4).
TEST_F(Stmt, AssignmentToAParameterIsSeven)
{
    Node* program = ProgramWithMain({Func(
        "f", TY_UNIT, Block({Assign("x", Int(2))}), {{Param("x", TY_INT)}})});
    EXPECT_EQ(Analyze(program), 7);
}

// The control variable of for is a new non-modifiable Int (Spec 5.3, p.11)
TEST_F(Stmt, AssignmentToTheForVariableIsSeven)
{
    Node* program = InUnitFunc(Block({For("i", Int(1), Int(10), nullptr, {},
                                          Block({Assign("i", Int(2))}))}));
    EXPECT_EQ(Analyze(program), 7);
}

// Writing a String into an Int val is both a write to a val and a type
// mismatch; the higher code wins (Spec 6, p.18), so it is 7, not 6.
TEST_F(Stmt, AWriteToAValOfAnotherTypeIsStillSeven)
{
    Node* program =
        InUnitFunc(Block({ValOf("x", TY_INT, Int(1)), Assign("x", Str("a"))}));
    EXPECT_EQ(Analyze(program), 7);
}

TEST_F(Stmt, AssignmentOfAnotherTypeToAVarIsSix)
{
    Node* program =
        InUnitFunc(Block({Var("x", Int(1)), Assign("x", Str("a"))}));
    EXPECT_EQ(Analyze(program), 6);
}

TEST_F(Stmt, AssignmentToAnUndefinedVariableIsThree)
{
    EXPECT_EQ(Analyze(InUnitFunc(Block({Assign("x", Int(2))}))), 3);
}

// --- if and while (Spec 2.4, 2.5, p.7) ---

TEST_F(Stmt, ANonBooleanConditionOfIfIsSix)
{
    Node* program =
        InUnitFunc(Block({If(Int(1), Block({Unit()}), Block({Unit()}))}));
    EXPECT_EQ(Analyze(program), 6);
}

TEST_F(Stmt, ANonBooleanConditionOfWhileIsSix)
{
    EXPECT_EQ(Analyze(InUnitFunc(Block({While(Str("a"), Block({Unit()}))}))),
              6);
}

// Without else (BOOLTHEN, Spec 5.2, p.10)
TEST_F(Stmt, AShortIfIsFine)
{
    EXPECT_EQ(Analyze(InUnitFunc(Block({If(True(), Block({Unit()}))}))), 0);
}

TEST_F(Stmt, AConditionMayBeAnyBooleanExpression)
{
    Node* cond = Bin(TOKEN_AND, Bool(true), Un(TOKEN_NOT, Bool(false)));
    EXPECT_EQ(Analyze(InUnitFunc(Block({While(cond, Block({Unit()}))}))), 0);
}

TEST_F(Stmt, TheBodyOfWhileIsItsOwnScope)
{
    Node* program = InUnitFunc(Block({
        While(True(), Block({Val("x", Int(1))})),
        While(True(), Block({Val("x", Int(2))})),
    }));
    EXPECT_EQ(Analyze(program), 0);
}

// --- for (#51, Spec 5.3, p.11) ---

TEST_F(Stmt, AForOverIntBoundsIsFine)
{
    Node* program =
        InUnitFunc(Block({For("i", Int(1), Int(10), Int(2), {},
                              Block({CallStmt("print", {{Ident("i")}})}))}));
    EXPECT_EQ(Analyze(program), 0);
}

TEST_F(Stmt, ADoubleBoundOfForIsSix)
{
    Node* program = InUnitFunc(
        Block({For("i", Int(1), Dbl(10.0), nullptr, {}, Block({Unit()}))}));
    EXPECT_EQ(Analyze(program), 6);
}

TEST_F(Stmt, ANonBooleanGuardIsSix)
{
    Node* program = InUnitFunc(
        Block({For("i", Int(1), Int(10), nullptr, {Int(3)}, Block({Unit()}))}));
    EXPECT_EQ(Analyze(program), 6);
}

TEST_F(Stmt, AGuardSeesTheControlVariable)
{
    Node* guard = Bin(TOKEN_NEQ, Ident("i"), Int(3));
    Node* program = InUnitFunc(
        Block({For("i", Int(0), Int(10), nullptr, {guard}, Block({Unit()}))}));
    EXPECT_EQ(Analyze(program), 0);
}

// The compiler checks a literal step only; a more involved expression ends in
// runtime error 40 instead (Spec 5.3, p.11)
TEST_F(Stmt, AZeroLiteralStepIsTen)
{
    Node* program = InUnitFunc(
        Block({For("i", Int(1), Int(10), Int(0), {}, Block({Unit()}))}));
    EXPECT_EQ(Analyze(program), 10);
}

TEST_F(Stmt, AComputedZeroStepIsNotCheckedStatically)
{
    Node* step = Bin(TOKEN_MINUS, Int(1), Int(1));
    Node* program = InUnitFunc(
        Block({For("i", Int(1), Int(10), step, {}, Block({Unit()}))}));
    EXPECT_EQ(Analyze(program), 0);
}

// The control variable is valid in the body, not after the loop
TEST_F(Stmt, TheControlVariableEndsWithTheLoop)
{
    Node* program = InUnitFunc(Block({
        For("i", Int(1), Int(10), nullptr, {}, Block({Unit()})),
        CallStmt("print", {{Ident("i")}}),
    }));
    EXPECT_EQ(Analyze(program), 3);
}

// Checks apply to unreachable code too (Spec p.7)
TEST_F(Stmt, UnreachableCodeIsCheckedAsWell)
{
    Node* program = ProgramWithMain(
        {Func("f", TY_UNIT,
              Block({Return(), CallStmt("print", {{Ident("nope")}})}))});
    EXPECT_EQ(Analyze(program), 3);
}

TEST_F(Stmt, AFalseBranchIsCheckedAsWell)
{
    Node* program = InUnitFunc(Block({If(
        Bool(false), Block({ValOf("x", TY_INT, Str("a"))}), Block({Unit()}))}));
    EXPECT_EQ(Analyze(program), 6);
}
