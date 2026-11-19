/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_SEMANTIC_INTERNAL_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_SEMANTIC_INTERNAL_H

#include "ast.h"
#include "symtable.h"

/*
Shared state of the analysis. Statements and control structures are in
semantic.c, expressions, calls and built-in functions in semantic_expr.c;
each needs the other (a body contains expressions, a branch of an if
expression contains statements), hence this header.
*/

/*
The error codes the analysis reports (Spec 6, p.18). They are named because
choosing between them is a rule of the specification, not a matter of
spelling: "the more specific code listed below takes precedence", i.e. the
higher code wins - 7 over 6 for a write to a val, 10 over 6 for a bare
return.
*/
#define SEM_ERR_UNDEFINED 3 /* undefined function, variable or @main */
#define SEM_ERR_REDEFINED 4 /* redefinition that is not allowed */
#define SEM_ERR_ARGS 5      /* number or type of arguments, @main parameter */
#define SEM_ERR_TYPE 6      /* type compatibility and type inference */
#define SEM_ERR_IMMUTABLE 7 /* write to a val or to a parameter */
#define SEM_ERR_OTHER 10    /* return not allowed, zero range step */
#define SEM_ERR_INTERNAL 99 /* allocation failed */

/*
BOOLTHEN (Spec 5.2, p.10) is an implemented extension, so Boolean is a full
type. Without it Boolean is only the internal type of a relational result
and cannot be stored, passed or returned (Spec 3, p.8) - that whole
restriction is one condition in sem_is_value_type(), nothing else in the
module knows about it (#75). Build with -DSEM_HAVE_BOOLTHEN=0 for the base
assignment.
*/
#ifndef SEM_HAVE_BOOLTHEN
#define SEM_HAVE_BOOLTHEN 1
#endif

typedef struct
{
    ScopeStack* scopes; /* the scopes open in the body being checked */
    FuncTable* funcs;   /* the signatures from the first pass */
    SymFunc* fn;        /* function whose body is being checked, else NULL */
    int err;            /* first error reported, 0 while all is well */
} Sem;

/* Records and prints an error; returns false, so it can be returned straight
 * out of a checking function. The first error is the one that counts, the
 * translation ends there. */
bool sem_fail(Sem* s, int code, Pos pos, const char* fmt, ...);

/* The name of the type as it is written in a program (Spec 1.3, p.4) */
const char* sem_type_name(Type type);
/* Int or Double, i.e. a type the arithmetic works on (Spec 3, p.8) */
bool sem_is_numeric(Type type);
/* May be the type of a variable, of a parameter or a return type - see
 * SEM_HAVE_BOOLTHEN */
bool sem_is_value_type(Type type);
/* Is a value of type src usable where target is expected? Either they match,
 * or it is the one implicit conversion of the language, Int widened to
 * Double (Spec 1.3, p.4) */
bool sem_assignable(Type target, Type src);

/*
Returns e, or a new N_CAST wrapping e when Int has to widen to Double; NULL
when allocation fails. The caller has to know the conversion exists
(sem_assignable) and has to assign the returned node back into its own
field - that is what puts the conversion into the tree (#49).
*/
Node* sem_coerce(Sem* s, Node* e, Type want);
/*
Checks the expression, verifies it is compatible with want and inserts the
conversion if one is needed. An incompatibility is reported as code, because
it differs by place: an argument of a call is 5 (Spec 4, p.9), an
assignment, an initialization and a returned value are 6. A type error
inside the expression itself is reported as 6 by sem_check_expr before that,
so foo("a" + 1) is 6 while foo(1.5) for an Int parameter is 5.
*/
Node* sem_convert(Sem* s, Node* e, Type want, int code, const char* what);

/* --- semantic_expr.c --- */

/* Resolves the type of the expression, writes it into e->type and returns
 * the node the caller has to store in its own field (it may be a freshly
 * inserted N_CAST). NULL on an error. */
Node* sem_check_expr(Sem* s, Node* e);
/* A call as a statement and as an expression, i.e. N_CALL and N_CALL_STMT */
Node* sem_check_call(Sem* s, Node* e);
/* The condition of an if or a while, or a guard of a for: has to be Boolean
 * (Spec 2.4, p.7) */
bool sem_check_cond(Sem* s, Node** slot, const char* what);
/* Is a node of that kind an expression? A one line body and a branch may be
 * an expression as well as a statement (grammar, rules 71-78), the kind is
 * all that tells them apart */
bool sem_is_expr_kind(NodeKind kind);

/* --- semantic.c --- */

/*
Checks the body of a function, a method, a branch or a loop and returns the
type of its result by rule 2 (Spec 2.3, p.6). TY_UNKNOWN means the body has
no usable result - typically a block ending with an if that does not satisfy
rule 3; that is not an error in itself, because the result of a loop body is
thrown away. *returns is set when the body always ends with a return
statement, so its result is not used at all. The caller opens and closes the
scope, so that it can add the parameters or the control variable (#40, #44).
*/
Type sem_check_body(Sem* s, Node* body, bool* returns);
/* The same for a body that brings its own scope, i.e. a branch of an if and
 * the body of a while - unlike a function body or a for, nothing is added */
Type sem_check_branch(Sem* s, Node* body, bool* returns);
/*
Wraps the result of the body in a conversion to want. Takes the address of
the field holding the body: a one line body may be an expression, and then
the whole node is replaced.
*/
bool sem_coerce_body_result(Sem* s, Node** body, Type want);
/*
The return type of the function, inferred from its body if need be (#42).
TY_UNKNOWN means it could not be inferred and the error is already reported.
*/
Type sem_ret_type(Sem* s, SymFunc* fn, Pos pos);
/* Checks the body of a function or a method, unless that already happened */
bool sem_check_function(Sem* s, SymFunc* fn);

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_SEMANTIC_INTERNAL_H
