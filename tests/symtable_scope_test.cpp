/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpysden00 - Denis Pys
*/

#include <gtest/gtest.h>

#include <cstdio>
#include <string>
#include <vector>

extern "C"
{
#include "../src/symtable.h"
}

namespace
{

SymVar Var(const char* name, Type type = TY_INT, bool is_var = false)
{
    SymVar v;
    v.name = name;
    v.type = type;
    v.is_var = is_var;
    v.initialized = true;
    return v;
}

class ScopeStackTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        stack = scope_stack_new();
        ASSERT_NE(stack, nullptr);
    }
    void TearDown() override
    {
        scope_stack_free(stack);
    }

    ScopeStack* stack = nullptr;
};

} // namespace

TEST(ScopeStackLifetime, FreeNullDoesNothing)
{
    scope_stack_free(nullptr);
}

TEST(ScopeStackLifetime, FreeWithOpenScopesReleasesThem)
{
    ScopeStack* stack = scope_stack_new();
    ASSERT_NE(stack, nullptr);
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var("a")), SYMTABLE_OK);
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var("b")), SYMTABLE_OK);
    scope_stack_free(stack); // no leak under ASan/valgrind
}

TEST_F(ScopeStackTest, DefineWithoutScopeIsInternal)
{
    EXPECT_EQ(scope_stack_define(stack, Var("a")), SYMTABLE_ERR_INTERNAL);
    EXPECT_EQ(scope_stack_lookup(stack, "a"), nullptr);
}

TEST_F(ScopeStackTest, LookupOnEmptyStackIsNull)
{
    EXPECT_EQ(scope_stack_lookup(stack, "a"), nullptr);
}

TEST_F(ScopeStackTest, PopOnEmptyStackDoesNothing)
{
    scope_stack_pop(stack);
    ASSERT_TRUE(scope_stack_push(stack));
    EXPECT_EQ(scope_stack_define(stack, Var("a")), SYMTABLE_OK);
}

TEST_F(ScopeStackTest, DefinedVariableIsFoundWithItsRecord)
{
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var("x", TY_STRING, true)),
              SYMTABLE_OK);

    SymVar* found = scope_stack_lookup(stack, "x");
    ASSERT_NE(found, nullptr);
    EXPECT_STREQ(found->name, "x");
    EXPECT_EQ(found->type, TY_STRING);
    EXPECT_TRUE(found->is_var);
    EXPECT_TRUE(found->initialized);
}

TEST_F(ScopeStackTest, UnknownNameIsNull)
{
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var("x")), SYMTABLE_OK);
    EXPECT_EQ(scope_stack_lookup(stack, "y"), nullptr);
}

TEST_F(ScopeStackTest, LookupComparesNamesNotPointers)
{
    char name[] = "count";
    char other[] = "count";
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var(name)), SYMTABLE_OK);
    EXPECT_NE(scope_stack_lookup(stack, other), nullptr);
}

TEST_F(ScopeStackTest, RecordIsCopied)
{
    SymVar v = Var("x", TY_INT);
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, v), SYMTABLE_OK);
    v.type = TY_BOOL;
    EXPECT_EQ(scope_stack_lookup(stack, "x")->type, TY_INT);
}

TEST_F(ScopeStackTest, SameNameTwiceInOneScopeIsRedefined)
{
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var("x", TY_INT)), SYMTABLE_OK);
    EXPECT_EQ(scope_stack_define(stack, Var("x", TY_STRING)),
              SYMTABLE_ERR_REDEFINED);
    // the first definition stays
    EXPECT_EQ(scope_stack_lookup(stack, "x")->type, TY_INT);
}

TEST_F(ScopeStackTest, InnerScopeSeesOuterVariables)
{
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var("outer")), SYMTABLE_OK);
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_TRUE(scope_stack_push(stack));
    EXPECT_NE(scope_stack_lookup(stack, "outer"), nullptr);
}

TEST_F(ScopeStackTest, InnerDefinitionShadowsOuterOne)
{
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var("x", TY_INT)), SYMTABLE_OK);
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var("x", TY_STRING)), SYMTABLE_OK);

    EXPECT_EQ(scope_stack_lookup(stack, "x")->type, TY_STRING);
}

TEST_F(ScopeStackTest, PopRevealsShadowedVariable)
{
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var("x", TY_INT)), SYMTABLE_OK);
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var("x", TY_STRING)), SYMTABLE_OK);
    scope_stack_pop(stack);

    EXPECT_EQ(scope_stack_lookup(stack, "x")->type, TY_INT);
}

TEST_F(ScopeStackTest, PopRemovesInnerVariables)
{
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var("inner")), SYMTABLE_OK);
    scope_stack_pop(stack);

    EXPECT_EQ(scope_stack_lookup(stack, "inner"), nullptr);
}

TEST_F(ScopeStackTest, NameCanBeDefinedAgainAfterItsScopeIsPopped)
{
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var("i")), SYMTABLE_OK);
    scope_stack_pop(stack);
    ASSERT_TRUE(scope_stack_push(stack));
    EXPECT_EQ(scope_stack_define(stack, Var("i")), SYMTABLE_OK);
}

TEST_F(ScopeStackTest, UpdateThroughLookupIsKept)
{
    ASSERT_TRUE(scope_stack_push(stack));
    SymVar v = Var("x", TY_UNKNOWN);
    v.initialized = false;
    ASSERT_EQ(scope_stack_define(stack, v), SYMTABLE_OK);

    SymVar* found = scope_stack_lookup(stack, "x");
    found->type = TY_DOUBLE;
    found->initialized = true;

    SymVar* again = scope_stack_lookup(stack, "x");
    EXPECT_EQ(again->type, TY_DOUBLE);
    EXPECT_TRUE(again->initialized);
}

TEST_F(ScopeStackTest, RecordKeepsItsAddressWhenTheScopeGrows)
{
    // names must outlive the table, like the AST arena does
    std::vector<std::string> names;
    for (int i = 0; i < 200; i++)
        names.push_back("v" + std::to_string(i));

    ASSERT_TRUE(scope_stack_push(stack));
    ASSERT_EQ(scope_stack_define(stack, Var(names[0].c_str())), SYMTABLE_OK);
    SymVar* first = scope_stack_lookup(stack, names[0].c_str());

    for (size_t i = 1; i < names.size(); i++)
        ASSERT_EQ(scope_stack_define(stack, Var(names[i].c_str())),
                  SYMTABLE_OK);

    EXPECT_EQ(scope_stack_lookup(stack, names[0].c_str()), first);
    for (const std::string& n : names)
        EXPECT_NE(scope_stack_lookup(stack, n.c_str()), nullptr) << n;
}

TEST_F(ScopeStackTest, DeepNestingKeepsEveryLevel)
{
    std::vector<std::string> names;
    for (int i = 0; i < 100; i++)
        names.push_back("d" + std::to_string(i));

    for (const std::string& n : names)
    {
        ASSERT_TRUE(scope_stack_push(stack));
        ASSERT_EQ(scope_stack_define(stack, Var(n.c_str())), SYMTABLE_OK);
    }
    for (const std::string& n : names)
        EXPECT_NE(scope_stack_lookup(stack, n.c_str()), nullptr) << n;

    for (size_t i = names.size(); i-- > 0;)
    {
        scope_stack_pop(stack);
        EXPECT_EQ(scope_stack_lookup(stack, names[i].c_str()), nullptr);
        if (i > 0)
            EXPECT_NE(scope_stack_lookup(stack, names[i - 1].c_str()), nullptr);
    }
}
