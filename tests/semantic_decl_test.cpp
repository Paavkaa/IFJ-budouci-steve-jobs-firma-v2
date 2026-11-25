/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

// First pass: signatures, @main and redefinitions (#42, #44, #46).
#include "semantic_test_util.h"

using namespace sem;

namespace
{
class Decl : public SemanticTest
{
};

// 1 < 2, i.e. a condition that is Boolean and always true
Node* True()
{
    return Bin(TOKEN_LT, Int(1), Int(2));
}
} // namespace

// --- @main (#46, Spec 2, p.4) ---

TEST_F(Decl, MissingMainIsThree)
{
    EXPECT_EQ(Analyze(Program({Func("f", TY_UNIT, Unit())})), 3);
}

TEST_F(Decl, TwoMainsAreFour)
{
    EXPECT_EQ(Analyze(Program({Main(Unit(), "a"), Main(Unit(), "b")})), 4);
}

TEST_F(Decl, MainWithAParameterIsFive)
{
    Node* main = Func("run", TY_UNIT, Unit(), {{Param("x", TY_INT)}});
    main->func_def.is_main = true;
    EXPECT_EQ(Analyze(Program({main})), 5);
}

TEST_F(Decl, MainReturningIntIsSix)
{
    Node* main = Func("run", TY_INT, Int(1));
    main->func_def.is_main = true;
    EXPECT_EQ(Analyze(Program({main})), 6);
}

TEST_F(Decl, MainWithAnEmptyParameterListIsFine)
{
    EXPECT_EQ(Analyze(Program({Main(Unit())})), 0);
}

// Spec 2, p.4 says the entry function must have no parameter; the
// parameterless form from PARAMLISTS has none, so it is allowed (#46).
TEST_F(Decl, MainWithoutAParameterListIsFine)
{
    Node* main = Func("run", TY_UNIT, Unit(), {});
    main->func_def.is_main = true;
    EXPECT_EQ(Analyze(Program({main})), 0);
}

TEST_F(Decl, MainWithAnInferredNonUnitResultIsSix)
{
    Node* main = FuncInfer("run", Int(1));
    main->func_def.is_main = true;
    EXPECT_EQ(Analyze(Program({main})), 6);
}

// --- function signatures (#42, Spec 2.3, p.6) ---

TEST_F(Decl, TwoFunctionsOfOneNameAreFour)
{
    EXPECT_EQ(Analyze(ProgramWithMain(
                  {Func("foo", TY_INT, Int(1)), Func("foo", TY_INT, Int(2))})),
              4);
}

TEST_F(Decl, CallOfAFunctionDefinedLaterIsFine)
{
    Node* program =
        Program({Main(Block({CallStmt("f")})), Func("f", TY_UNIT, Unit())});
    EXPECT_EQ(Analyze(program), 0);
}

TEST_F(Decl, MutualRecursionOfAnnotatedFunctionsIsFine)
{
    Node* program = ProgramWithMain(
        {Func("a", TY_INT, Call("b")), Func("b", TY_INT, Call("a"))});
    EXPECT_EQ(Analyze(program), 0);
}

TEST_F(Decl, DirectRecursionOfAnAnnotatedFunctionIsFine)
{
    EXPECT_EQ(Analyze(ProgramWithMain({Func("a", TY_INT, Call("a"))})), 0);
}

// A return type annotation is mandatory for direct and indirect recursion
// (Spec 2.3, p.6), so a cycle without one cannot be inferred: error 6, never
// "try again" (#42).
TEST_F(Decl, IndirectRecursionWithoutAnAnnotationIsSix)
{
    Node* program =
        ProgramWithMain({FuncInfer("a", Call("b")), FuncInfer("b", Call("a"))});
    EXPECT_EQ(Analyze(program), 6);
}

TEST_F(Decl, DirectRecursionWithoutAnAnnotationIsSix)
{
    EXPECT_EQ(Analyze(ProgramWithMain({FuncInfer("a", Call("a"))})), 6);
}

// The annotation is needed by every function of the cycle, also when another
// one has it - its return type must not be inferred from the annotated one
// (#170). Neither may the order of the definitions matter.
TEST_F(Decl, CycleThroughAnAnnotatedFunctionIsSix)
{
    Node* program = ProgramWithMain(
        {Func("ping", TY_INT, Call("pong")), FuncInfer("pong", Call("ping"))});
    EXPECT_EQ(Analyze(program), 6);
}

TEST_F(Decl, CycleThroughAnAnnotatedFunctionDefinedLaterIsSix)
{
    Node* program = ProgramWithMain(
        {FuncInfer("pong", Call("ping")), Func("ping", TY_INT, Call("pong"))});
    EXPECT_EQ(Analyze(program), 6);
}

TEST_F(Decl, ThreeFunctionCycleWithOneUnannotatedIsSix)
{
    Node* program = ProgramWithMain({Func("a", TY_INT, Call("b")),
                                     FuncInfer("b", Call("c")),
                                     Func("c", TY_INT, Call("a"))});
    EXPECT_EQ(Analyze(program), 6);
}

// a -> b -> a is found first; c -> b leads into a function already explored
// whose component is still open, and that edge puts c on a cycle too
TEST_F(Decl, CycleClosedThroughAnExploredFunctionIsSix)
{
    Node* program = ProgramWithMain(
        {Func("a", TY_INT, Bin(TOKEN_PLUS, Call("b"), Call("c"))),
         Func("b", TY_INT, Call("a")), FuncInfer("c", Call("b"))});
    EXPECT_EQ(Analyze(program), 6);
}

TEST_F(Decl, CycleOfMethodsWithOneUnannotatedIsSix)
{
    Node* g = Method("g", TY_UNKNOWN, Member(Ident("value"), "h"), {});
    g->ext_method.has_ret_type = false;
    Node* program = ProgramWithMain(
        {Extension(Param("value", TY_INT),
                   {g, Method("h", TY_INT, Member(Ident("value"), "g"), {})})});
    EXPECT_EQ(Analyze(program), 6);
}

// Calling into a cycle does not make the caller part of it
TEST_F(Decl, UnannotatedCallerOfARecursiveFunctionIsFine)
{
    Node* program = ProgramWithMain(
        {FuncInfer("f", Call("g")), Func("g", TY_INT, Call("g"))});
    EXPECT_EQ(Analyze(program), 0);
}

TEST_F(Decl, AnInferredReturnTypeIsUsedByItsCaller)
{
    Node* call = Call("f");
    Node* program =
        ProgramWithMain({Func("g", TY_UNIT, Block({ExprStmt(call)})),
                         FuncInfer("f", Str("a"))});
    ASSERT_EQ(Analyze(program), 0);
    EXPECT_EQ(call->type, TY_STRING);
}

// A method name has to be unique only within its receiver type
// (Spec 5.9, p.16), so these three foo are three records.
TEST_F(Decl, AFunctionAndMethodsOfOneNameCoexist)
{
    Node* program = ProgramWithMain({
        Func("foo", TY_INT, Int(1), {{Param("x", TY_INT)}}),
        Extension(Param("value", TY_INT), {Method("foo", TY_STRING, Str("a"))}),
        Extension(Param("value", TY_STRING),
                  {Method("foo", TY_STRING, Str("b"))}),
    });
    EXPECT_EQ(Analyze(program), 0);
}

TEST_F(Decl, OneMethodNameTwiceForOneReceiverIsFour)
{
    Node* program = ProgramWithMain(
        {Extension(Param("value", TY_INT), {Method("twice", TY_INT, Int(1)),
                                            Method("twice", TY_INT, Int(2))})});
    EXPECT_EQ(Analyze(program), 4);
}

// --- redefinitions (#44, Spec 2.2, p.5) ---

TEST_F(Decl, OneNameTwiceInOneBlockIsFour)
{
    Node* program = ProgramWithMain({Func(
        "f", TY_UNIT, Block({Val("x", Int(1)), Val("x", Int(2)), Unit()}))});
    EXPECT_EQ(Analyze(program), 4);
}

TEST_F(Decl, OneNameInTwoSiblingBlocksIsFine)
{
    Node* program =
        ProgramWithMain({Func("f", TY_UNIT,
                              Block({If(True(), Block({Val("x", Int(1))}),
                                        Block({Val("x", Int(2))}))}))});
    EXPECT_EQ(Analyze(program), 0);
}

// Shadowing a variable of the enclosing block is legal (Spec 2.2, p.5)
TEST_F(Decl, ShadowingInANestedBlockIsFine)
{
    Node* program = ProgramWithMain(
        {Func("f", TY_UNIT,
              Block({Val("x", Int(1)), If(True(), Block({Val("x", Str("a"))}),
                                          Block({Unit()}))}))});
    EXPECT_EQ(Analyze(program), 0);
}

// Parameters behave as local variables of the body (Spec 2.3, p.6), so they
// live in the same scope as the body and a val of that name is a redefinition.
TEST_F(Decl, AValOfAParameterNameIsFour)
{
    Node* program =
        ProgramWithMain({Func("f", TY_UNIT, Block({Val("x", Int(5)), Unit()}),
                              {{Param("x", TY_INT)}})});
    EXPECT_EQ(Analyze(program), 4);
}

// Parameter names must be unique across all lists (PARAMLISTS, Spec 5.10,
// p.17)
TEST_F(Decl, OneParameterNameInTwoListsIsFour)
{
    Node* program =
        ProgramWithMain({Func("add", TY_INT, Ident("a"),
                              {{Param("a", TY_INT)}, {Param("a", TY_INT)}})});
    EXPECT_EQ(Analyze(program), 4);
}

TEST_F(Decl, DistinctParameterNamesInTwoListsAreFine)
{
    Node* program = ProgramWithMain(
        {Func("add", TY_INT, Bin(TOKEN_PLUS, Ident("a"), Ident("b")),
              {{Param("a", TY_INT)}, {Param("b", TY_INT)}})});
    EXPECT_EQ(Analyze(program), 0);
}

// The receiver is the single explicitly typed parameter of the method
// (Spec 5.9, p.16), so it shares the scope with the parameters too.
TEST_F(Decl, AParameterNamedLikeTheReceiverIsFour)
{
    Node* program = ProgramWithMain({Extension(
        Param("value", TY_INT),
        {Method("plus", TY_INT, Ident("value"), {{Param("value", TY_INT)}})})});
    EXPECT_EQ(Analyze(program), 4);
}
