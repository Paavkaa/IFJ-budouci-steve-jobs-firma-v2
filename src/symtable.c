/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpysden00 - Denis Pys
*/

#include "symtable.h"

#include "hashtable.h"

#include <stdlib.h>

/*
Scope stack: a growing array of hash tables, one per open block, the
innermost one last. A lookup walks the array from the end, so an inner
definition shadows an outer one and popping a scope reveals it again.

Each table owns its records: a SymVar is copied to the heap and the table
frees it (free_value = free) when the scope is popped. The records live
outside the table, so the pointer a lookup returns stays valid even when the
table grows and rehashes its slots (hashtable.h, ht_insert).
*/

#define SCOPE_STACK_INITIAL_CAP 8

struct ScopeStack
{
    Hashtable** scopes; /* scopes[0] outermost, scopes[count - 1] innermost */
    size_t count;
    size_t cap;
};

ScopeStack* scope_stack_new(void)
{
    ScopeStack* stack = calloc(1, sizeof *stack);
    return stack;
}

void scope_stack_free(ScopeStack* stack)
{
    if (stack == NULL)
        return;
    while (stack->count > 0)
        scope_stack_pop(stack);
    free(stack->scopes);
    free(stack);
}

bool scope_stack_push(ScopeStack* stack)
{
    if (stack->count == stack->cap)
    {
        size_t cap = stack->cap == 0 ? SCOPE_STACK_INITIAL_CAP : stack->cap * 2;
        Hashtable** scopes = realloc(stack->scopes, cap * sizeof *scopes);
        if (scopes == NULL)
            return false;
        stack->scopes = scopes;
        stack->cap = cap;
    }

    Hashtable* scope = ht_new(free);
    if (scope == NULL)
        return false;
    stack->scopes[stack->count++] = scope;
    return true;
}

void scope_stack_pop(ScopeStack* stack)
{
    if (stack->count == 0)
        return;
    ht_free(stack->scopes[--stack->count]);
}

SymtableResult scope_stack_define(ScopeStack* stack, SymVar var)
{
    if (stack->count == 0)
        return SYMTABLE_ERR_INTERNAL;

    SymVar* record = malloc(sizeof *record);
    if (record == NULL)
        return SYMTABLE_ERR_INTERNAL;
    *record = var;

    /* the table does not take a record it refuses, so free it here */
    switch (ht_insert(stack->scopes[stack->count - 1], record->name, record))
    {
    case HT_OK:
        return SYMTABLE_OK;
    case HT_DUPLICATE:
        free(record);
        return SYMTABLE_ERR_REDEFINED;
    case HT_ERR_INTERNAL:
    default:
        free(record);
        return SYMTABLE_ERR_INTERNAL;
    }
}

SymVar* scope_stack_lookup(const ScopeStack* stack, const char* name)
{
    for (size_t i = stack->count; i-- > 0;)
    {
        SymVar* found = ht_lookup(stack->scopes[i], name);
        if (found != NULL)
            return found;
    }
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
