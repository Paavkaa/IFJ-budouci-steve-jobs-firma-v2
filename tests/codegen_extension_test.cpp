// Tests for extension methods: definitions (#175) and calls (#176).
/*
 * AI coworked, refactor, tested:
 *   prompt: issues #175, "Emit code for extension method definitions", and
 *   #176, "Emit code for extension method calls"
 */
#include "codegen_test_util.h"

using namespace cg;

namespace
{

using Lines = std::vector<std::string>;

class ExtensionTest : public CodegenTest
{
  protected:
    // The type semantic analysis resolved for an expression node
    static Node* Typed(Node* expr, Type type)
    {
        expr->type = type;
        return expr;
    }

    // One parameter list per inner initializer list, none for a method
    // without parentheses
    static Node*
    Method(const char* name, Type ret_type, Node* body,
           std::initializer_list<std::initializer_list<Node*>> param_lists = {})
    {
        Node* method = New(N_EXT_METHOD);
        method->ext_method.name = ast_strdup(name);
        method->ext_method.ret_type = ret_type;
        method->ext_method.has_ret_type = true;
        method->ext_method.body = body;
        for (auto params : param_lists)
        {
            Node* list = New(N_PARAM_LIST);
            for (Node* param : params)
            {
                list_append(&list->param_list.params, param);
            }
            list_append(&method->ext_method.param_lists, list);
        }
        return method;
    }

    static Node* Extension(Node* receiver, std::initializer_list<Node*> methods)
    {
        Node* ext = New(N_EXT_BLOCK);
        ext->ext_block.receiver = receiver;
        for (Node* method : methods)
        {
            list_append(&ext->ext_block.methods, method);
        }
        return ext;
    }

    // receiver.name(...) with the given argument lists, none for a call
    // without parentheses
    static Node* MethodCall(
        Node* receiver, const char* name, Type type,
        std::initializer_list<std::initializer_list<Node*>> arg_lists = {})
    {
        Node* member = New(N_MEMBER);
        member->member.receiver = receiver;
        member->member.name = ast_strdup(name);
        AddArgLists(&member->member.arg_lists, arg_lists);
        return Typed(member, type);
    }

    // extension (value: Int) def twice: Int = value * 2
    static Node* IntTwice()
    {
        Node* body = Typed(
            Bin(TOKEN_MUL, Typed(Ident("value"), TY_INT), Int(2)), TY_INT);
        return Extension(Param("value", TY_INT),
                         {Method("twice", TY_INT, body)});
    }

    // The instructions of the code labelled label, up to its first RETURN
    static Lines Code(const Output& out, const std::string& label)
    {
        long at = out.Find("LABEL " + label);
        EXPECT_GE(at, 0) << label;
        if (at < 0)
        {
            return {};
        }
        long end = out.Find("RETURN", static_cast<size_t>(at));
        return Lines(out.lines.begin() + at + 1, out.lines.begin() + end + 1);
    }
};

TEST_F(ExtensionTest, MethodIsAFunctionWithTheReceiverAsFirstParameter)
{
    Output out = Generate(Program({Main("run", Block({})), IntTwice()}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Code(out, "$Int%twice"),
              (Lines{"PUSHFRAME", "PUSHS LF@%p1", "PUSHS int@2", "MULS",
                     "POPFRAME", "RETURN"}));
}

TEST_F(ExtensionTest, MethodParametersFollowTheReceiver)
{
    // extension (value: Int) def addBoth(a: Int)(b: Int): Int = b
    Node* method = Method("addBoth", TY_INT, Typed(Ident("b"), TY_INT),
                          {{Param("a", TY_INT)}, {Param("b", TY_INT)}});
    Output out = Generate(Program(
        {Main("run", Block({})), Extension(Param("value", TY_INT), {method})}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(Code(out, "$Int%addBoth"),
              (Lines{"PUSHFRAME", "PUSHS LF@%p3", "POPFRAME", "RETURN"}));
}

TEST_F(ExtensionTest, LabelsKeepMethodsOfTypesAndFunctionsApart)
{
    // show on Int and on String, and a function show (Spec 5.9, p.16)
    Node* on_int =
        Extension(Param("v", TY_INT), {Method("show", TY_STRING, String("i"))});
    Node* on_string = Extension(Param("v", TY_STRING),
                                {Method("show", TY_STRING, String("s"))});
    Node* show = Func("show", TY_STRING, String("f"), {{}});
    Output out =
        Generate(Program({Main("run", Block({})), on_int, on_string, show}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.Count("LABEL $Int%show"), 1u);
    EXPECT_EQ(out.Count("LABEL $String%show"), 1u);
    EXPECT_EQ(out.Count("LABEL $show"), 1u);
}

TEST_F(ExtensionTest, CallPassesTheReceiverFirst)
{
    // x.plus(12)
    Node* plus =
        Extension(Param("value", TY_INT),
                  {Method("plus", TY_INT, Typed(Ident("other"), TY_INT),
                          {{Param("other", TY_INT)}})});
    Node* call =
        MethodCall(Typed(Ident("x"), TY_INT), "plus", TY_INT, {{Int(12)}});
    Output out = Generate(Program(
        {Main("run", Block({Var("x", Int(6)), Var("r", call)})), plus}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long frame = out.Find("MOVE LF@x$1 int@6");
    ASSERT_GE(frame, 0);
    EXPECT_EQ(
        Lines(out.lines.begin() + frame + 1, out.lines.begin() + frame + 9),
        (Lines{"CREATEFRAME", "DEFVAR TF@%p1", "MOVE TF@%p1 LF@x$1",
               "DEFVAR TF@%p2", "MOVE TF@%p2 int@12", "CALL $Int%plus",
               "POPS LF@r$2", "POPFRAME"}));
}

TEST_F(ExtensionTest, CallWithoutParenthesesHasOnlyTheReceiver)
{
    // x.twice
    Node* call = MethodCall(Typed(Ident("x"), TY_INT), "twice", TY_INT);
    Output out = Generate(Program(
        {Main("run", Block({Var("x", Int(6)), Var("r", call)})), IntTwice()}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long move = out.Find("MOVE TF@%p1 LF@x$1");
    ASSERT_GE(move, 0);
    EXPECT_EQ(out.lines[move + 1], "CALL $Int%twice");
}

TEST_F(ExtensionTest, ReceiverThatIsNotATermIsEvaluatedBeforeTheFrame)
{
    // (2 + 3).twice
    Node* sum = Typed(Bin(TOKEN_PLUS, Int(2), Int(3)), TY_INT);
    Node* call = MethodCall(sum, "twice", TY_INT);
    Output out =
        Generate(Program({Main("run", Block({Var("r", call)})), IntTwice()}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long add = out.Find("ADDS");
    ASSERT_GE(add, 0);
    EXPECT_EQ(Lines(out.lines.begin() + add + 1, out.lines.begin() + add + 5),
              (Lines{"CREATEFRAME", "DEFVAR TF@%p1", "POPS TF@%p1",
                     "CALL $Int%twice"}));
}

TEST_F(ExtensionTest, ChainedCallsUseTheResultAsTheNextReceiver)
{
    // x.twice.twice
    Node* inner = MethodCall(Typed(Ident("x"), TY_INT), "twice", TY_INT);
    Node* outer = MethodCall(inner, "twice", TY_INT);
    Output out = Generate(Program(
        {Main("run", Block({Var("x", Int(6)), Var("r", outer)})), IntTwice()}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    EXPECT_EQ(out.Count("CALL $Int%twice"), 2u);
    long first = out.Find("CALL $Int%twice");
    EXPECT_EQ(out.lines[first + 1], "CREATEFRAME");
    EXPECT_EQ(out.lines[first + 3], "POPS TF@%p1");
}

TEST_F(ExtensionTest, DiscardedResultIsPopped)
{
    Node* call = MethodCall(Typed(Ident("x"), TY_INT), "twice", TY_INT);
    Output out = Generate(Program(
        {Main("run", Block({Var("x", Int(6)), ExprStmt(call)})), IntTwice()}));
    ASSERT_EQ(out.rc, CODEGEN_OK);
    long call_at = out.Find("CALL $Int%twice");
    ASSERT_GE(call_at, 0);
    EXPECT_EQ(out.lines[call_at + 1], "POPS GF@%tmp");
}

TEST_F(ExtensionTest, UnknownMethodIsAnInternalError)
{
    // semantic analysis rejects a method the type does not have
    Node* call = MethodCall(Typed(Ident("x"), TY_INT), "thrice", TY_INT);
    Output out = Generate(Program(
        {Main("run", Block({Var("x", Int(6)), Var("r", call)})), IntTwice()}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

TEST_F(ExtensionTest, ExtensionWithoutReceiverIsAnInternalError)
{
    Output out =
        Generate(Program({Main("run", Block({})), Extension(nullptr, {})}));
    EXPECT_EQ(out.rc, CODEGEN_ERR_INTERNAL);
}

} // namespace
