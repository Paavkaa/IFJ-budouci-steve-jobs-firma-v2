/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpysden00 - Denis Pys
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_SYMTABLE_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_SYMTABLE_H

#include "ast.h"
#include <stdbool.h>

/*
Symbol table: the only interface semantic analysis uses for names. Every
scope is one table from hashtable.h (#16); the rest of the compiler never
calls the hash table directly.

Only semantic analysis fills the table (#40), the parser just builds the AST
and never touches it. The first pass inserts every function, because a call
may come before the definition (Spec 2.3). The second pass pushes a scope for
every function body, including the "= expr" form, and defines the parameters
there (is_var false, initialized true); every N_BLOCK gets its own scope too,
popped on the way out. On an error semantic analysis just frees the stack and
the function table, scope_stack_free also frees the scopes still open.

Names are not copied, they must outlive the table (AST names live in the
arena until ast_release_all). The function signatures are a contract, the
records may still get new fields.
*/

typedef enum
{
    SYMTABLE_OK,
    SYMTABLE_ERR_REDEFINED, /* error 4 (Spec 2.2) */
    SYMTABLE_ERR_INTERNAL   /* allocation failed, error 99 */
} SymtableResult;

/* A variable or a formal parameter */
typedef struct
{
    const char* name;
    Type type;        /* TY_UNKNOWN until inferred from the initializer */
    bool is_var;      /* var; val and formal parameters cannot be written */
    bool initialized; /* false while its own initializer is checked */
} SymVar;

typedef struct ScopeStack ScopeStack;

/* Creates a stack with no scope, NULL if allocation fails */
ScopeStack* scope_stack_new(void);
/* Frees the stack and every scope still on it; NULL does nothing */
void scope_stack_free(ScopeStack* stack);

/* Opens a scope for a block (function body, branch, loop body). False if
 * allocation fails. */
bool scope_stack_push(ScopeStack* stack);
/* Closes the innermost scope, its variables disappear. Does nothing on an
 * empty stack. */
void scope_stack_pop(ScopeStack* stack);

/*
Defines var in the innermost scope. A name from an outer scope is shadowed,
the same name twice in one scope is SYMTABLE_ERR_REDEFINED (Spec 2.2).
The record is copied; SYMTABLE_ERR_INTERNAL also when no scope is open.
*/
SymtableResult scope_stack_define(ScopeStack* stack, SymVar var);

/*
Finds name from the innermost scope outwards (Spec 2.2). Returns the stored
record, which semantic analysis may update (type, initialized), valid until
its scope is popped; NULL if the name is not visible (error 3).
*/
SymVar* scope_stack_lookup(const ScopeStack* stack, const char* name);

/*
A user function or an extension method (EXTKW). Kept apart from the scope
stack: a function can be called before its definition (Spec 2.3).
*/
typedef struct
{
    const char* name;
    /* N_PARAM_LIST nodes of the definition with the names and types of the
     * parameters; empty for a function without a parameter list
     * (PARAMLISTS) */
    const List* param_lists;
    Type ret_type;     /* TY_UNKNOWN until inferred from the body */
    bool has_ret_type; /* written in the header */
    bool is_main;
    bool is_method; /* extension method, called only on its receiver */
    Type receiver;  /* receiver type of a method */
} SymFunc;

typedef struct FuncTable FuncTable;

/* Creates an empty table, NULL if allocation fails */
FuncTable* func_table_new(void);
/* Frees the table; NULL does nothing */
void func_table_free(FuncTable* table);

/*
Inserts the signature of func, its body is not needed (first pass). Functions
cannot be overloaded, the same name twice is SYMTABLE_ERR_REDEFINED (Spec
2.3); for methods only within one receiver type (Spec 5.9). The record is
copied.
*/
SymtableResult func_table_insert(FuncTable* table, SymFunc func);

/* Finds the function name, NULL if there is none (error 3). The record may be
 * updated (ret_type). Methods are not found here. */
SymFunc* func_table_lookup(const FuncTable* table, const char* name);
/* Finds the method name of the receiver type, NULL if there is none */
SymFunc* func_table_lookup_method(const FuncTable* table, Type receiver,
                                  const char* name);

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_SYMTABLE_H
