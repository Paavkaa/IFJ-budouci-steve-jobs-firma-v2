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

/*
 * AI refactored and tested
 */
struct ScopeStack
{
    Hashtable** scopes; /* scopes[0] outermost, scopes[count - 1] innermost */
    size_t count;
    size_t cap;
};

/*
 * AI refactored and tested
 */
ScopeStack* scope_stack_new(void)
{
    ScopeStack* stack = calloc(1, sizeof *stack);
    return stack;
}

/*
 * AI refactored and tested
 */
void scope_stack_free(ScopeStack* stack)
{
    if (stack == NULL)
        return;
    while (stack->count > 0)
        scope_stack_pop(stack);
    free(stack->scopes);
    free(stack);
}

/*
 * AI refactored and tested
 */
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

/*
 * AI refactored and tested
 */
void scope_stack_pop(ScopeStack* stack)
{
    if (stack->count == 0)
        return;
    ht_free(stack->scopes[--stack->count]);
}

/*
 * AI refactored and tested
 */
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

/*
 * AI refactored and tested
 */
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

/*
Function table: one hash table for the functions and one per receiver type
for the extension methods (EXTKW). A method name has to be unique only within
its receiver type (Spec 5.9), and a method is never found as a function, so
each of them is a separate namespace. The method tables are created on the
first method of their type; most programs have none.

Records are owned by the tables the same way as in the scope stack.
*/

/* Receiver types that can have methods: every Type but TY_UNKNOWN */
#define RECEIVER_COUNT TY_UNKNOWN

/*
 * AI refactored and tested
 */
struct FuncTable
{
    Hashtable* functions;
    Hashtable* methods[RECEIVER_COUNT]; /* indexed by the receiver type */
};

/*
 * AI refactored and tested
 */
FuncTable* func_table_new(void)
{
    FuncTable* table = calloc(1, sizeof *table);
    if (table == NULL)
        return NULL;
    table->functions = ht_new(free);
    if (table->functions == NULL)
    {
        free(table);
        return NULL;
    }
    return table;
}

/*
 * AI refactored and tested
 */
void func_table_free(FuncTable* table)
{
    if (table == NULL)
        return;
    ht_free(table->functions);
    for (size_t i = 0; i < RECEIVER_COUNT; i++)
        ht_free(table->methods[i]);
    free(table);
}

/*
 * AI refactored and tested
 */
static bool is_receiver(Type type)
{
    return (unsigned)type < RECEIVER_COUNT;
}

/*
 * AI refactored and tested
 */
SymtableResult func_table_insert(FuncTable* table, SymFunc func)
{
    Hashtable* target = table->functions;
    if (func.is_method)
    {
        /* the receiver is written with its type, so TY_UNKNOWN is a bug */
        if (!is_receiver(func.receiver))
            return SYMTABLE_ERR_INTERNAL;
        if (table->methods[func.receiver] == NULL)
        {
            table->methods[func.receiver] = ht_new(free);
            if (table->methods[func.receiver] == NULL)
                return SYMTABLE_ERR_INTERNAL;
        }
        target = table->methods[func.receiver];
    }

    SymFunc* record = malloc(sizeof *record);
    if (record == NULL)
        return SYMTABLE_ERR_INTERNAL;
    *record = func;

    switch (ht_insert(target, record->name, record))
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

/*
 * AI refactored and tested
 */
SymFunc* func_table_lookup(const FuncTable* table, const char* name)
{
    return ht_lookup(table->functions, name);
}

/*
 * AI refactored and tested
 */
SymFunc* func_table_lookup_method(const FuncTable* table, Type receiver,
                                  const char* name)
{
    if (!is_receiver(receiver) || table->methods[receiver] == NULL)
        return NULL;
    return ht_lookup(table->methods[receiver], name);
}
