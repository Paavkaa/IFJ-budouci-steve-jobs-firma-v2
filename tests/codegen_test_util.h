// Shared helpers for the code generator tests: build a small AST by hand
// (the parser does not exist yet) and capture what codegen_generate writes.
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
