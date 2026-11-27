/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpysden00 - Denis Pys
*/

/*
 * AI coworked, refactor, tested:
 *   prompt: issue #19, "Implement the global function table"
 */

#include <gtest/gtest.h>

#include <string>
#include <vector>

extern "C"
{
#include "../src/symtable.h"
}

namespace
{

SymFunc Func(const char* name, Type ret_type = TY_UNIT)
{
    SymFunc f = {};
    f.name = name;
    f.param_lists = nullptr;
    f.ret_type = ret_type;
    f.has_ret_type = true;
    f.is_main = false;
    f.is_method = false;
    f.receiver = TY_UNKNOWN;
    return f;
}

SymFunc Method(Type receiver, const char* name, Type ret_type = TY_UNIT)
{
    SymFunc f = Func(name, ret_type);
    f.is_method = true;
    f.receiver = receiver;
    return f;
}

class FuncTableTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        table = func_table_new();
        ASSERT_NE(table, nullptr);
    }
    void TearDown() override
    {
        func_table_free(table);
    }

    FuncTable* table = nullptr;
};

} // namespace

TEST(FuncTableLifetime, FreeNullDoesNothing)
{
    func_table_free(nullptr);
}

TEST(FuncTableLifetime, FreeWithFunctionsAndMethodsReleasesThem)
{
    FuncTable* table = func_table_new();
    ASSERT_NE(table, nullptr);
    ASSERT_EQ(func_table_insert(table, Func("f")), SYMTABLE_OK);
    ASSERT_EQ(func_table_insert(table, Method(TY_INT, "twice")), SYMTABLE_OK);
    func_table_free(table); // no leak under ASan
}

TEST_F(FuncTableTest, EmptyTableFindsNothing)
{
    EXPECT_EQ(func_table_lookup(table, "f"), nullptr);
    EXPECT_EQ(func_table_lookup_method(table, TY_INT, "f"), nullptr);
}

TEST_F(FuncTableTest, InsertedFunctionIsFoundWithItsRecord)
{
    List params = {nullptr, nullptr};
    SymFunc f = Func("main", TY_UNIT);
    f.param_lists = &params;
    f.is_main = true;
    f.has_ret_type = false;
    ASSERT_EQ(func_table_insert(table, f), SYMTABLE_OK);

    SymFunc* found = func_table_lookup(table, "main");
    ASSERT_NE(found, nullptr);
    EXPECT_STREQ(found->name, "main");
    EXPECT_EQ(found->param_lists, &params);
    EXPECT_EQ(found->ret_type, TY_UNIT);
    EXPECT_FALSE(found->has_ret_type);
    EXPECT_TRUE(found->is_main);
    EXPECT_FALSE(found->is_method);
}

TEST_F(FuncTableTest, LookupComparesNamesNotPointers)
{
    char name[] = "foo";
    char other[] = "foo";
    ASSERT_EQ(func_table_insert(table, Func(name)), SYMTABLE_OK);
    EXPECT_NE(func_table_lookup(table, other), nullptr);
}

TEST_F(FuncTableTest, UnknownFunctionIsNull)
{
    ASSERT_EQ(func_table_insert(table, Func("foo")), SYMTABLE_OK);
    EXPECT_EQ(func_table_lookup(table, "bar"), nullptr);
}

TEST_F(FuncTableTest, RecordIsCopied)
{
    SymFunc f = Func("f", TY_INT);
    ASSERT_EQ(func_table_insert(table, f), SYMTABLE_OK);
    f.ret_type = TY_STRING;
    EXPECT_EQ(func_table_lookup(table, "f")->ret_type, TY_INT);
}

TEST_F(FuncTableTest, SameFunctionTwiceIsRedefined)
{
    ASSERT_EQ(func_table_insert(table, Func("f", TY_INT)), SYMTABLE_OK);
    // no overloading, even with a different signature (Spec 2.3)
    EXPECT_EQ(func_table_insert(table, Func("f", TY_STRING)),
              SYMTABLE_ERR_REDEFINED);
    EXPECT_EQ(func_table_lookup(table, "f")->ret_type, TY_INT);
}

TEST_F(FuncTableTest, UpdateThroughLookupIsKept)
{
    SymFunc f = Func("f", TY_UNKNOWN);
    f.has_ret_type = false;
    ASSERT_EQ(func_table_insert(table, f), SYMTABLE_OK);

    func_table_lookup(table, "f")->ret_type = TY_DOUBLE;
    EXPECT_EQ(func_table_lookup(table, "f")->ret_type, TY_DOUBLE);
}

TEST_F(FuncTableTest, RecordKeepsItsAddressWhenTheTableGrows)
{
    std::vector<std::string> names;
    for (int i = 0; i < 200; i++)
        names.push_back("f" + std::to_string(i));

    ASSERT_EQ(func_table_insert(table, Func(names[0].c_str())), SYMTABLE_OK);
    SymFunc* first = func_table_lookup(table, names[0].c_str());
    for (size_t i = 1; i < names.size(); i++)
        ASSERT_EQ(func_table_insert(table, Func(names[i].c_str())),
                  SYMTABLE_OK);

    EXPECT_EQ(func_table_lookup(table, names[0].c_str()), first);
    for (const std::string& n : names)
        EXPECT_NE(func_table_lookup(table, n.c_str()), nullptr) << n;
}

TEST_F(FuncTableTest, MethodIsFoundOnlyForItsReceiver)
{
    ASSERT_EQ(func_table_insert(table, Method(TY_INT, "twice", TY_INT)),
              SYMTABLE_OK);

    SymFunc* found = func_table_lookup_method(table, TY_INT, "twice");
    ASSERT_NE(found, nullptr);
    EXPECT_TRUE(found->is_method);
    EXPECT_EQ(found->receiver, TY_INT);
    EXPECT_EQ(found->ret_type, TY_INT);

    EXPECT_EQ(func_table_lookup_method(table, TY_STRING, "twice"), nullptr);
}

TEST_F(FuncTableTest, MethodIsNotAFunction)
{
    ASSERT_EQ(func_table_insert(table, Method(TY_INT, "twice")), SYMTABLE_OK);
    EXPECT_EQ(func_table_lookup(table, "twice"), nullptr);
}

TEST_F(FuncTableTest, FunctionIsNotAMethod)
{
    ASSERT_EQ(func_table_insert(table, Func("twice")), SYMTABLE_OK);
    EXPECT_EQ(func_table_lookup_method(table, TY_INT, "twice"), nullptr);
}

TEST_F(FuncTableTest, FunctionAndMethodMayShareAName)
{
    ASSERT_EQ(func_table_insert(table, Func("twice", TY_STRING)), SYMTABLE_OK);
    EXPECT_EQ(func_table_insert(table, Method(TY_INT, "twice", TY_INT)),
              SYMTABLE_OK);

    EXPECT_EQ(func_table_lookup(table, "twice")->ret_type, TY_STRING);
    EXPECT_EQ(func_table_lookup_method(table, TY_INT, "twice")->ret_type,
              TY_INT);
}

TEST_F(FuncTableTest, SameMethodNameOnDifferentReceiversIsAllowed)
{
    // Spec 5.9: the name may not repeat for the same type only
    ASSERT_EQ(func_table_insert(table, Method(TY_INT, "show", TY_INT)),
              SYMTABLE_OK);
    ASSERT_EQ(func_table_insert(table, Method(TY_STRING, "show", TY_STRING)),
              SYMTABLE_OK);
    ASSERT_EQ(func_table_insert(table, Method(TY_DOUBLE, "show", TY_DOUBLE)),
              SYMTABLE_OK);

    EXPECT_EQ(func_table_lookup_method(table, TY_INT, "show")->ret_type,
              TY_INT);
    EXPECT_EQ(func_table_lookup_method(table, TY_STRING, "show")->ret_type,
              TY_STRING);
    EXPECT_EQ(func_table_lookup_method(table, TY_DOUBLE, "show")->ret_type,
              TY_DOUBLE);
}

TEST_F(FuncTableTest, SameMethodTwiceOnOneReceiverIsRedefined)
{
    ASSERT_EQ(func_table_insert(table, Method(TY_INT, "twice", TY_INT)),
              SYMTABLE_OK);
    EXPECT_EQ(func_table_insert(table, Method(TY_INT, "twice", TY_STRING)),
              SYMTABLE_ERR_REDEFINED);
    EXPECT_EQ(func_table_lookup_method(table, TY_INT, "twice")->ret_type,
              TY_INT);
}

TEST_F(FuncTableTest, MethodOnUnknownReceiverIsInternal)
{
    EXPECT_EQ(func_table_insert(table, Method(TY_UNKNOWN, "m")),
              SYMTABLE_ERR_INTERNAL);
    EXPECT_EQ(func_table_lookup_method(table, TY_UNKNOWN, "m"), nullptr);
}
