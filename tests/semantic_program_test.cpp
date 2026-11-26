/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

// The example programs printed in the specification, built as ASTs: they have
// to come out clean, and they exercise the passes together rather than one
// check at a time.
#include "semantic_test_util.h"

using namespace sem;

namespace
{
class SpecProgram : public SemanticTest
{
};
} // namespace

/*
Spec 2, p.4:

  def factorial(n: Int): Int =
    var result = 1
    var i: Int = n
    while i > 1 do
      result = result * i
      i = i - 1
    result

  @main def runFoo(): Unit =
    val n = readInt()
    val result = factorial(n)
    print(result)
    print("\n")
*/
TEST_F(SpecProgram, Factorial)
{
    Node* result_of_body = ExprStmt(Ident("result"));
    Node* factorial =
        Func("factorial", TY_INT,
             Block({
                 Var("result", Int(1)),
                 VarOf("i", TY_INT, Ident("n")),
                 While(Bin(TOKEN_GT, Ident("i"), Int(1)),
                       Block({
                           Assign("result",
                                  Bin(TOKEN_MUL, Ident("result"), Ident("i"))),
                           Assign("i", Bin(TOKEN_MINUS, Ident("i"), Int(1))),
                       })),
                 result_of_body,
             }),
             {{Param("n", TY_INT)}});

    Node* main = Main(Block({
                          Val("n", Call("readInt")),
                          Val("result", Call("factorial", {{Ident("n")}})),
                          CallStmt("print", {{Ident("result")}}),
                          CallStmt("print", {{Str("\n")}}),
                      }),
                      "runFoo");

    ASSERT_EQ(Analyze(Program({factorial, main})), 0);
    // the value of the body is the last expression, and it is the Int the
    // header promises
    EXPECT_EQ(result_of_body->type, TY_INT);
}

/*
Spec 5.10, p.17 (PARAMLISTS):

  def answer: Int = 42
  def answerWithParens(): Int = 42
  def add(a: Int)(b: Int)(c: Int): Int = a + b + c
  def offset()(value: Int): Int = value + 1

  @main def run(): Unit =
    val x = answer
    val y = answerWithParens()
    val sum = add(x)(y)(1)
    val result = offset()(sum)
    print(result)
*/
TEST_F(SpecProgram, ParameterLists)
{
    Node* answer = Func("answer", TY_INT, Int(42), {});
    Node* with_parens = Func("answerWithParens", TY_INT, Int(42));
    Node* add = Func(
        "add", TY_INT,
        Bin(TOKEN_PLUS, Ident("a"), Bin(TOKEN_PLUS, Ident("b"), Ident("c"))),
        {{Param("a", TY_INT)}, {Param("b", TY_INT)}, {Param("c", TY_INT)}});
    Node* offset =
        Func("offset", TY_INT, Bin(TOKEN_PLUS, Ident("value"), Int(1)),
             {{}, {Param("value", TY_INT)}});

    Node* bare_answer = Ident("answer");
    Node* main = Main(Block({
        Val("x", bare_answer),
        Val("y", Call("answerWithParens")),
        Val("sum", Call("add", {{Ident("x")}, {Ident("y")}, {Int(1)}})),
        Val("result", Call("offset", {{}, {Ident("sum")}})),
        CallStmt("print", {{Ident("result")}}),
    }));

    ASSERT_EQ(Analyze(Program({answer, with_parens, add, offset, main})), 0);
    // the parameterless call was written as a bare name, so the semantics had
    // to turn it into a call (#43)
    EXPECT_EQ(bare_answer->kind, N_CALL);
    EXPECT_EQ(bare_answer->type, TY_INT);
}

/*
Spec 5.9, p.16 (EXTKW), with the VALMEM member the example uses:

  extension (value: Int)
    def twice: Int = value * 2
    def foo(): String = "foo" + value.toString
    def plus(other: Int): Int = value + other

  def someFn() =
    val x: Int = 6
    val y = x.twice
    val z = x.foo()
    val w = x.plus(12)
*/
TEST_F(SpecProgram, ExtensionMethods)
{
    Node* extension = Extension(
        Param("value", TY_INT),
        {
            Method("twice", TY_INT, Bin(TOKEN_MUL, Ident("value"), Int(2)), {}),
            Method("foo", TY_STRING,
                   Bin(TOKEN_PLUS, Str("foo"),
                       Member(Ident("value"), "toString"))),
            Method("plus", TY_INT,
                   Bin(TOKEN_PLUS, Ident("value"), Ident("other")),
                   {{Param("other", TY_INT)}}),
        });

    Node* twice = Member(Ident("x"), "twice");
    Node* foo = Member(Ident("x"), "foo", {{}});
    Node* plus = Member(Ident("x"), "plus", {{Int(12)}});
    Node* some_fn = FuncInfer("someFn", Block({
                                            ValOf("x", TY_INT, Int(6)),
                                            Val("y", twice),
                                            Val("z", foo),
                                            Val("w", plus),
                                        }));

    ASSERT_EQ(Analyze(ProgramWithMain({extension, some_fn})), 0);
    EXPECT_EQ(twice->type, TY_INT);
    EXPECT_EQ(foo->type, TY_STRING);
    EXPECT_EQ(plus->type, TY_INT);
}

/*
Spec 5.3, p.11 (CONTROL), the for loop with a guard:

  val limit = 10
  for
    i <- 0 until limit
    if i != 3
    if i < 8
  do
    print(i)
*/
TEST_F(SpecProgram, ForWithGuards)
{
    Node* loop = For(
        "i", Int(0), Ident("limit"), nullptr,
        {Bin(TOKEN_NEQ, Ident("i"), Int(3)), Bin(TOKEN_LT, Ident("i"), Int(8))},
        Block({CallStmt("print", {{Ident("i")}})}));
    loop->for_stmt.range = RANGE_UNTIL;

    Node* main = Main(Block({ValOf("limit", TY_INT, Int(10)), loop}));
    EXPECT_EQ(Analyze(Program({main})), 0);
}

/*
Spec 5.3, p.11 (CONTROL), if as an expression:

  var x = -5
  val absolute = if x < 0 then 0 - x else x
*/
TEST_F(SpecProgram, IfAsAnExpression)
{
    Node* expr = IfExpr(Bin(TOKEN_LT, Ident("x"), Int(0)),
                        Bin(TOKEN_MINUS, Int(0), Ident("x")), Ident("x"));
    Node* absolute = Val("absolute", expr);
    Node* main = Main(Block({
        Var("x", Un(TOKEN_MINUS, Int(5))),
        absolute,
        CallStmt("print", {{Ident("absolute")}}),
    }));

    ASSERT_EQ(Analyze(Program({main})), 0);
    EXPECT_EQ(absolute->type, TY_INT);
}
