/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpysden00 - Denis Pys
*/

#include "symtable.h"

/* Stub until hashtable.h (#16) exists: it compiles and fixes the API, every
 * call fails. */

ScopeStack* scope_stack_new(void)
{
    return NULL;
}

void scope_stack_free(ScopeStack* stack)
{
    (void)stack;
}

bool scope_stack_push(ScopeStack* stack)
{
    (void)stack;
    return false;
}

void scope_stack_pop(ScopeStack* stack)
{
    (void)stack;
}

SymtableResult scope_stack_define(ScopeStack* stack, SymVar var)
{
    (void)stack;
    (void)var;
    return SYMTABLE_ERR_INTERNAL;
}

SymVar* scope_stack_lookup(const ScopeStack* stack, const char* name)
{
    (void)stack;
    (void)name;
    return NULL;
}

FuncTable* func_table_new(void)
{
    return NULL;
}

void func_table_free(FuncTable* table)
{
    (void)table;
}

SymtableResult func_table_insert(FuncTable* table, SymFunc func)
{
    (void)table;
    (void)func;
    return SYMTABLE_ERR_INTERNAL;
}

SymFunc* func_table_lookup(const FuncTable* table, const char* name)
{
    (void)table;
    (void)name;
    return NULL;
}

SymFunc* func_table_lookup_method(const FuncTable* table, Type receiver,
                                  const char* name)
{
    (void)table;
    (void)receiver;
    (void)name;
    return NULL;
}
