/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

// Shared helpers for the semantic analysis tests: the parser does not exist
// yet, so every test program is an AST built by hand. One builder per node
// kind, named after the construct it stands for, so a test reads roughly like
// the IFJ26 source it means.
#ifndef SEMANTIC_TEST_UTIL_H
#define SEMANTIC_TEST_UTIL_H

#include <gtest/gtest.h>

#include <fcntl.h>
#include <initializer_list>
#include <unistd.h>

extern "C"
{
#include "../src/ast.h"
#include "../src/semantic.h"
#include "../src/symtable.h"
}

namespace sem
{

inline int next_line = 1;

inline Node* New(NodeKind kind)
{
    Node* node = ast_new(kind, next_line++, 1);
    EXPECT_NE(node, nullptr);
    return node;
}

// --- expressions ---

inline Node* Int(int64_t value)
{
    Node* node = New(N_INT_LIT);
    node->int_lit.value = value;
    return node;
}

inline Node* Dbl(double value)
{
    Node* node = New(N_DOUBLE_LIT);
    node->double_lit.value = value;
    return node;
}

inline Node* Str(const char* value)
{
    Node* node = New(N_STRING_LIT);
    node->string_lit.value = ast_strdup(value);
    return node;
}

inline Node* Bool(bool value)
{
    Node* node = New(N_BOOL_LIT);
    node->bool_lit.value = value;
    return node;
}

inline Node* Ident(const char* name)
{
    Node* node = New(N_IDENT);
    node->ident.name = ast_strdup(name);
    return node;
}

// The literal () has no node of its own: the parser writes it as N_IDENT
// named "()" (UNIT_LITERAL_NAME, #153).
inline Node* Unit()
{
    return Ident("()");
}

inline Node* Bin(token_type_t op, Node* lhs, Node* rhs)
{
    Node* node = New(N_BIN_OP);
    node->bin_op.op = op;
    node->bin_op.lhs = lhs;
    node->bin_op.rhs = rhs;
    return node;
}

inline Node* Un(token_type_t op, Node* operand)
{
    Node* node = New(N_UNARY_OP);
    node->unary_op.op = op;
    node->unary_op.operand = operand;
    return node;
}

// One N_ARG_LIST per inner list; {} means no list at all, which is how a
// function without a parameter list is called (PARAMLISTS).
inline void
FillArgs(List* target,
         std::initializer_list<std::initializer_list<Node*>> arg_lists)
{
    for (auto args : arg_lists)
    {
        Node* list = New(N_ARG_LIST);
        for (Node* arg : args)
        {
            list_append(&list->arg_list.args, arg);
        }
        list_append(target, list);
    }
}

inline Node*
Call(const char* name,
     std::initializer_list<std::initializer_list<Node*>> arg_lists = {{}})
{
    Node* node = New(N_CALL);
    node->call.name = ast_strdup(name);
    FillArgs(&node->call.arg_lists, arg_lists);
    return node;
}

inline Node*
CallStmt(const char* name,
         std::initializer_list<std::initializer_list<Node*>> arg_lists = {{}})
{
    Node* node = New(N_CALL_STMT);
    node->call_stmt.name = ast_strdup(name);
    FillArgs(&node->call_stmt.arg_lists, arg_lists);
    return node;
}

// No argument list by default, the way a value member and a parameterless
// extension method are written (VALMEM, EXTKW).
inline Node*
Member(Node* receiver, const char* name,
       std::initializer_list<std::initializer_list<Node*>> arg_lists = {})
{
    Node* node = New(N_MEMBER);
    node->member.receiver = receiver;
    node->member.name = ast_strdup(name);
    FillArgs(&node->member.arg_lists, arg_lists);
    return node;
}

inline Node* IfExpr(Node* cond, Node* then_body, Node* else_body)
{
    Node* node = New(N_IF_EXPR);
    node->if_expr.cond = cond;
    node->if_expr.then_body = then_body;
    node->if_expr.else_body = else_body;
    return node;
}

// --- statements ---

inline Node* Block(std::initializer_list<Node*> stmts)
{
    Node* node = New(N_BLOCK);
    for (Node* stmt : stmts)
    {
        list_append(&node->block.stmts, stmt);
    }
    return node;
}

inline Node* ExprStmt(Node* expr)
{
    Node* node = New(N_EXPR_STMT);
    node->expr_stmt.expr = expr;
    return node;
}

inline Node* Def(bool is_var, const char* name, Node* init)
{
    Node* node = New(N_VAR_DEF);
    node->var_def.is_var = is_var;
    node->var_def.name = ast_strdup(name);
    node->var_def.init = init;
    return node;
}

inline Node* Val(const char* name, Node* init)
{
    return Def(false, name, init);
}
inline Node* Var(const char* name, Node* init)
{
    return Def(true, name, init);
}

inline Node* Annotated(Node* def, Type type)
{
    def->var_def.has_annotation = true;
    def->var_def.ann_type = type;
    return def;
}

inline Node* ValOf(const char* name, Type type, Node* init)
{
    return Annotated(Val(name, init), type);
}

inline Node* VarOf(const char* name, Type type, Node* init)
{
    return Annotated(Var(name, init), type);
}

inline Node* Assign(const char* name, Node* value)
{
    Node* node = New(N_ASSIGN);
    node->assign.name = ast_strdup(name);
    node->assign.value = value;
    return node;
}

inline Node* Return(Node* value = nullptr)
{
    Node* node = New(N_RETURN_STMT);
    node->return_stmt.value = value;
    return node;
}

inline Node* If(Node* cond, Node* then_body, Node* else_body = nullptr)
{
    Node* node = New(N_IF_STMT);
    node->if_stmt.cond = cond;
    node->if_stmt.then_body = then_body;
    node->if_stmt.else_body = else_body;
    return node;
}

inline Node* While(Node* cond, Node* body)
{
    Node* node = New(N_WHILE_STMT);
    node->while_stmt.cond = cond;
    node->while_stmt.body = body;
    return node;
}

inline Node* For(const char* name, Node* from, Node* to, Node* step,
                 std::initializer_list<Node*> guards, Node* body)
{
    Node* node = New(N_FOR_STMT);
    node->for_stmt.name = ast_strdup(name);
    node->for_stmt.from = from;
    node->for_stmt.range = RANGE_TO;
    node->for_stmt.to = to;
    node->for_stmt.step = step;
    for (Node* guard : guards)
    {
        list_append(&node->for_stmt.guards, guard);
    }
    node->for_stmt.body = body;
    return node;
}

// --- definitions ---

inline Node* Param(const char* name, Type type)
{
    Node* node = New(N_PARAM);
    node->param.name = ast_strdup(name);
    node->param.type = type;
    return node;
}

using ParamLists = std::initializer_list<std::initializer_list<Node*>>;

inline void FillParams(List* target, ParamLists param_lists)
{
    for (auto params : param_lists)
    {
        Node* list = New(N_PARAM_LIST);
        for (Node* param : params)
        {
            list_append(&list->param_list.params, param);
        }
        list_append(target, list);
    }
}

// Annotated return type. {{}} is one empty parameter list, i.e. def f(), {}
// is a function without a parameter list, i.e. def f (PARAMLISTS).
inline Node* Func(const char* name, Type ret_type, Node* body,
                  ParamLists param_lists = {{}})
{
    Node* node = New(N_FUNC_DEF);
    node->func_def.name = ast_strdup(name);
    node->func_def.ret_type = ret_type;
    node->func_def.has_ret_type = true;
    node->func_def.body = body;
    FillParams(&node->func_def.param_lists, param_lists);
    return node;
}

// Without a return type in the header, so it is inferred from the body.
inline Node* FuncInfer(const char* name, Node* body,
                       ParamLists param_lists = {{}})
{
    Node* node = Func(name, TY_UNKNOWN, body, param_lists);
    node->func_def.has_ret_type = false;
    node->func_def.ret_type = TY_INT; // a leftover the semantics must ignore
    return node;
}

inline Node* Main(Node* body, const char* name = "run")
{
    Node* node = Func(name, TY_UNIT, body);
    node->func_def.is_main = true;
    return node;
}

inline Node* Method(const char* name, Type ret_type, Node* body,
                    ParamLists param_lists = {{}})
{
    Node* node = New(N_EXT_METHOD);
    node->ext_method.name = ast_strdup(name);
    node->ext_method.ret_type = ret_type;
    node->ext_method.has_ret_type = true;
    node->ext_method.body = body;
    FillParams(&node->ext_method.param_lists, param_lists);
    return node;
}

inline Node* Extension(Node* receiver, std::initializer_list<Node*> methods)
{
    Node* node = New(N_EXT_BLOCK);
    node->ext_block.receiver = receiver;
    for (Node* method : methods)
    {
        list_append(&node->ext_block.methods, method);
    }
    return node;
}

inline Node* Program(std::initializer_list<Node*> items)
{
    Node* node = New(N_PROGRAM);
    for (Node* item : items)
    {
        list_append(&node->program.items, item);
    }
    return node;
}

// Every program needs exactly one function marked @main (Spec 2, p.4), so
// tests that are not about @main itself get a trivial one appended.
inline Node* ProgramWithMain(std::initializer_list<Node*> items)
{
    Node* node = Program(items);
    list_append(&node->program.items, Main(Unit()));
    return node;
}

// --- running the analysis ---

// The analysis describes its error on stderr, which would only drown the test
// output; a test asserts on the returned code.
class Quiet
{
  public:
    Quiet()
    {
        fflush(stderr);
        saved_ = dup(STDERR_FILENO);
        int null = open("/dev/null", O_WRONLY);
        if (null >= 0)
        {
            dup2(null, STDERR_FILENO);
            close(null);
        }
    }
    ~Quiet()
    {
        fflush(stderr);
        if (saved_ >= 0)
        {
            dup2(saved_, STDERR_FILENO);
            close(saved_);
        }
    }
    Quiet(const Quiet&) = delete;
    Quiet& operator=(const Quiet&) = delete;

  private:
    int saved_ = -1;
};

// Returns 0 or the error code from Spec 6, p.18. The scope stack is created
// and freed here, the way main.c does it (#40).
inline int Analyze(Node* program)
{
    Quiet quiet;
    ScopeStack* scopes = scope_stack_new();
    EXPECT_NE(scopes, nullptr);
    int rc = semantic_analyze(program, scopes);
    scope_stack_free(scopes);
    return rc;
}

class SemanticTest : public ::testing::Test
{
  protected:
    void TearDown() override
    {
        ast_release_all();
    }
};

} // namespace sem

#endif // SEMANTIC_TEST_UTIL_H
