// Shared helpers for the code generator tests: build a small AST by hand
// (no parser or semantic analysis needed) and capture what codegen_generate
// writes.
/*
 * AI coworked, refactor, tested:
 *   prompt: issues #52, #53, #59 and #66
 */
#ifndef CODEGEN_TEST_UTIL_H
#define CODEGEN_TEST_UTIL_H

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <sstream>
#include <string>
#include <vector>

extern "C" {
#include "../src/ast.h"
#include "../src/codegen.h"
}

namespace cg {

struct Output {
    int rc;
    std::string text;
    std::vector<std::string> lines;

    // Index of the first line equal to line, -1 if there is none.
    long Find(const std::string &line, size_t from = 0) const {
        for (size_t i = from; i < lines.size(); i++) {
            if (lines[i] == line) {
                return static_cast<long>(i);
            }
        }
        return -1;
    }

    size_t Count(const std::string &line) const {
        return static_cast<size_t>(std::count(lines.begin(), lines.end(), line));
    }
};

// Runs the generator into a temporary stream (tests may create files, the
// translator itself must not) and returns its result and output.
inline Output Generate(const Node *program) {
    Output result{};
    FILE *stream = tmpfile();
    EXPECT_NE(stream, nullptr);
    result.rc = codegen_generate(program, stream);
    rewind(stream);
    int c;
    while ((c = fgetc(stream)) != EOF) {
        result.text += static_cast<char>(c);
    }
    fclose(stream);
    std::istringstream in(result.text);
    std::string line;
    while (std::getline(in, line)) {
        result.lines.push_back(line);
    }
    return result;
}

inline int next_line = 1;

inline Node *New(NodeKind kind) { return ast_new(kind, next_line++, 1); }

inline Node *Block(std::initializer_list<Node *> stmts) {
    Node *block = New(N_BLOCK);
    for (Node *stmt : stmts) {
        list_append(&block->block.stmts, stmt);
    }
    return block;
}

inline Node *Param(const char *name, Type type) {
    Node *param = New(N_PARAM);
    param->param.name = ast_strdup(name);
    param->param.type = type;
    return param;
}

// One parameter list per inner initializer list (PARAMLISTS).
inline Node *Func(const char *name, Type ret_type, Node *body,
                  std::initializer_list<std::initializer_list<Node *>>
                      param_lists = {{}},
                  bool is_main = false) {
    Node *func = New(N_FUNC_DEF);
    func->func_def.name = ast_strdup(name);
    func->func_def.ret_type = ret_type;
    func->func_def.has_ret_type = true;
    func->func_def.body = body;
    func->func_def.is_main = is_main;
    for (auto params : param_lists) {
        Node *list = New(N_PARAM_LIST);
        for (Node *param : params) {
            list_append(&list->param_list.params, param);
        }
        list_append(&func->func_def.param_lists, list);
    }
    return func;
}

inline Node *Int(int64_t value) {
    Node *lit = New(N_INT_LIT);
    lit->int_lit.value = value;
    return lit;
}

inline Node *Double(double value) {
    Node *lit = New(N_DOUBLE_LIT);
    lit->double_lit.value = value;
    return lit;
}

inline Node *String(const char *value) {
    Node *lit = New(N_STRING_LIT);
    lit->string_lit.value = ast_strdup(value);
    return lit;
}

inline Node *Bool(bool value) {
    Node *lit = New(N_BOOL_LIT);
    lit->bool_lit.value = value;
    return lit;
}

inline Node *Ident(const char *name) {
    Node *ident = New(N_IDENT);
    ident->ident.name = ast_strdup(name);
    return ident;
}

inline Node *Var(const char *name, Node *init, bool is_var = true) {
    Node *def = New(N_VAR_DEF);
    def->var_def.is_var = is_var;
    def->var_def.name = ast_strdup(name);
    def->var_def.init = init;
    return def;
}

inline Node *Assign(const char *name, Node *value) {
    Node *assign = New(N_ASSIGN);
    assign->assign.name = ast_strdup(name);
    assign->assign.value = value;
    return assign;
}

// One argument list per inner initializer list (PARAMLISTS).
inline void AddArgLists(List *lists,
                        std::initializer_list<std::initializer_list<Node *>>
                            arg_lists) {
    for (auto args : arg_lists) {
        Node *list = New(N_ARG_LIST);
        for (Node *arg : args) {
            list_append(&list->arg_list.args, arg);
        }
        list_append(lists, list);
    }
}

inline Node *Call(const char *name,
                  std::initializer_list<std::initializer_list<Node *>>
                      arg_lists = {{}}) {
    Node *call = New(N_CALL);
    call->call.name = ast_strdup(name);
    AddArgLists(&call->call.arg_lists, arg_lists);
    return call;
}

inline Node *Bin(token_type_t op, Node *lhs, Node *rhs) {
    Node *bin = New(N_BIN_OP);
    bin->bin_op.op = op;
    bin->bin_op.lhs = lhs;
    bin->bin_op.rhs = rhs;
    return bin;
}

inline Node *Cast(Node *operand, Type from = TY_INT, Type to = TY_DOUBLE) {
    Node *cast = New(N_CAST);
    cast->cast.from = from;
    cast->cast.to = to;
    cast->cast.operand = operand;
    return cast;
}

inline Node *ExprStmt(Node *expr) {
    Node *stmt = New(N_EXPR_STMT);
    stmt->expr_stmt.expr = expr;
    return stmt;
}

// A call used as a statement: N_EXPR_STMT around N_CALL, as the parser builds
// it.
inline Node *CallStmt(const char *name,
                      std::initializer_list<std::initializer_list<Node *>>
                          arg_lists = {{}}) {
    return ExprStmt(Call(name, arg_lists));
}

inline Node *Main(const char *name, Node *body) {
    return Func(name, TY_UNIT, body, {{}}, true);
}

inline Node *Program(std::initializer_list<Node *> items) {
    Node *program = New(N_PROGRAM);
    for (Node *item : items) {
        list_append(&program->program.items, item);
    }
    return program;
}

class CodegenTest : public ::testing::Test {
  protected:
    void TearDown() override { ast_release_all(); }
};

} // namespace cg

#endif // CODEGEN_TEST_UTIL_H
