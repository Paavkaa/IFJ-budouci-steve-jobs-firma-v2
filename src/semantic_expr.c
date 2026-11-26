/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

#include "semantic_internal.h"

#include <string.h>

/*
Type calculus of expressions (#48a) and of calls (#45). Every checking
function returns the node the caller has to store back into its own field and
leaves the resolved type in node->type - that way a subexpression is not typed
twice and an inserted conversion reaches the tree without Node** (#49).
*/

/*
 * AI refactor:
 *   prompt: "Change the checking functions so that each returns the node
 *   the caller stores back into its own field, instead of taking a Node**,
 *   so an inserted conversion reaches the tree and no subexpression is
 *   typed twice."
 */

/* --- built-in functions (Spec 4, p.8) --- */

/*
The placeholder type Any (Spec 4, p.8): a value of any type may stand in that
parameter. The Type enum has no such member and should not get one - the type
of a real parameter is never TY_UNKNOWN, so it serves as the marker.
*/
#define P_ANY TY_UNKNOWN

#define BUILTIN_MAX_PARAMS 3

typedef struct
{
    const char* name;
    Type ret;
    size_t params; /* arity; there is exactly one parameter list */
    Type param[BUILTIN_MAX_PARAMS];
} Builtin;

/*
A static table, not a row of ifs: the arity and the parameter types are data,
so they are compared by the same walk as for a user function (#45). The param
entries above the arity are never read.
*/
/*
 * AI review:
 *   prompt: "Compare the builtins table with the built-in functions in the
 *   IFJ26 specification, including extensions. List missing functions,
 *   extra ones, and any wrong arity, parameter type or return type."
 * AI refactor:
 *   prompt: "Replace the chain of ifs that checks the built-in functions
 *   with a static table of name, return type and parameter types, so the
 *   arguments are checked by the same walk as for a user function."
 */
static const Builtin builtins[] = {
    {"print", TY_UNIT, 1, {P_ANY}},
    {"readLine", TY_STRING, 0, {0}},
    {"readInt", TY_INT, 0, {0}},
    {"readDouble", TY_DOUBLE, 0, {0}},
    {"readBoolean", TY_BOOL, 0, {0}}, /* BOOLTHEN (Spec 5.2, p.10) */
    {"toStr", TY_STRING, 1, {P_ANY}},
    {"toInt", TY_INT, 1, {TY_DOUBLE}},
    {"strLength", TY_INT, 1, {TY_STRING}},
    {"subStr", TY_STRING, 3, {TY_STRING, TY_INT, TY_INT}},
    {"ord", TY_INT, 2, {TY_STRING, TY_INT}},
    {"chr", TY_STRING, 1, {TY_INT}},
};

/*
Value members (VALMEM, Spec 5.4, p.12): exactly these four are supported and
they are written without an argument list. P_ANY as the receiver type means
any value.
*/
static const struct
{
    Type recv;
    const char* name;
    Type ret;
} members[] = {
    {P_ANY, "toString", TY_STRING},
    {TY_DOUBLE, "toInt", TY_INT},
    {TY_DOUBLE, "floor", TY_DOUBLE},
    {TY_STRING, "length", TY_INT},
};

static const Builtin* builtin_find(const char* name)
{
    for (size_t i = 0; i < sizeof builtins / sizeof *builtins; i++)
    {
        if (strcmp(builtins[i].name, name) == 0)
            return &builtins[i];
    }
    return NULL;
}

/* The result type of a value member, TY_UNKNOWN when there is no such
 * member for that receiver type */
static Type member_result(Type recv, const char* name)
{
    for (size_t i = 0; i < sizeof members / sizeof *members; i++)
    {
        if (strcmp(members[i].name, name) != 0)
            continue;
        if (members[i].recv == P_ANY || members[i].recv == recv)
            return members[i].ret;
    }
    return TY_UNKNOWN;
}

/* --- lists --- */

static size_t list_count(const List* list)
{
    size_t count = 0;
    for (const Node* item = list->head; item != NULL; item = item->next)
        count++;
    return count;
}

/* Puts repl where old was; prev is the predecessor of old, NULL for the
 * head of the list */
static void list_replace(List* list, Node* prev, Node* old, Node* repl)
{
    repl->next = old->next;
    old->next = NULL;
    if (prev == NULL)
        list->head = repl;
    else
        prev->next = repl;
    if (list->tail == old)
        list->tail = repl;
}

/* --- arguments of a call (#45) --- */

/*
Walks one argument list against the types of the parameters. The types come
either from the definition (params, the first N_PARAM node of the list) or
from the table of built-in functions (types); the other source is always NULL.

The order of the checks is fixed: the type of the argument expression is
resolved first, which may give 6, and only then compared with the type of the
parameter, which gives 5 (Spec 4, p.9).
*/
static bool check_arg_list(Sem* s, Pos pos, const char* name, List* args,
                           const Node* params, const Type* types, size_t count)
{
    size_t given = list_count(args);
    if (given != count)
        return sem_fail(s, SEM_ERR_ARGS, pos,
                        "%s expects %zu argument(s), got %zu", name, count,
                        given);

    Node* prev = NULL;
    Node* arg = args->head;
    for (size_t i = 0; arg != NULL; i++)
    {
        Type want = params != NULL ? params->param.type : types[i];
        Node* next = arg->next; /* a conversion overwrites arg->next */
        Node* value;

        if (want == P_ANY)
        {
            /* Any does not mean "do not check": print("a" + 1) is still
             * 6, only the type of the argument itself does not matter */
            value = sem_check_expr(s, arg);
            if (value != NULL && !sem_is_value_type(value->type))
            {
                sem_fail(s, SEM_ERR_ARGS, value->pos,
                         "a value of type %s cannot be passed",
                         sem_type_name(value->type));
                value = NULL;
            }
        }
        else
        {
            value = sem_convert(s, arg, want, SEM_ERR_ARGS, "argument");
        }

        if (value == NULL)
            return false;
        if (value != arg)
            list_replace(args, prev, arg, value);

        prev = value;
        arg = next;
        if (params != NULL)
            params = params->next;
    }
    return true;
}

/*
Compares the argument lists with the parameter lists of the definition. A
wrong number of lists, a wrong number of arguments in any of them and an
incompatible type all lead to 5 (PARAMLISTS, Spec 5.10, p.17) - an empty list
cannot be left out either, which is what tells foo and foo() apart.
*/
static bool check_args(Sem* s, Pos pos, const char* name, List* args,
                       const List* params)
{
    size_t want = params != NULL ? list_count(params) : 0;
    size_t given = list_count(args);
    if (given != want)
        return sem_fail(s, SEM_ERR_ARGS, pos,
                        "%s expects %zu argument list(s), got %zu", name, want,
                        given);

    const Node* plist = params != NULL ? params->head : NULL;
    for (Node* alist = args->head; alist != NULL; alist = alist->next)
    {
        if (!check_arg_list(s, pos, name, &alist->arg_list.args,
                            plist->param_list.params.head, NULL,
                            list_count(&plist->param_list.params)))
            return false;
        plist = plist->next;
    }
    return true;
}

static Node* check_builtin(Sem* s, Node* e, const Builtin* b, List* args)
{
    /* a built-in function is called with exactly one argument list */
    if (list_count(args) != 1)
    {
        sem_fail(s, SEM_ERR_ARGS, e->pos,
                 "%s expects exactly one argument list", b->name);
        return NULL;
    }
    if (!check_arg_list(s, e->pos, b->name, &args->head->arg_list.args, NULL,
                        b->param, b->params))
        return NULL;
    e->type = b->ret;
    return e;
}

/* --- the kinds of expression --- */

/*
The literal () has no node kind of its own, the parser writes it as an
N_IDENT named "()" (UNIT_LITERAL_NAME, #153). It has to be caught before the
name is looked up, otherwise it would be an undefined variable, i.e. error 3.
*/
#define UNIT_LITERAL "()"

/*
A name on its own is either a variable or a call of a function without a
parameter list (PARAMLISTS, Spec 5.10, p.17) - the parser cannot decide
between the two, so the analysis has to (#43). A variable wins, so that it
can shadow a function.
*/
static Node* check_ident(Sem* s, Node* e)
{
    const char* name = e->ident.name;

    if (strcmp(name, UNIT_LITERAL) == 0)
    {
        e->type = TY_UNIT;
        return e;
    }

    SymVar* var = scope_stack_lookup(s->scopes, name);
    if (var != NULL)
    {
        e->type = var->type;
        return e;
    }

    SymFunc* fn = func_table_lookup(s->funcs, name);
    if (fn == NULL)
    {
        sem_fail(s, SEM_ERR_UNDEFINED, e->pos, "undefined variable %s", name);
        return NULL;
    }
    if (fn->param_lists != NULL && fn->param_lists->head != NULL)
    {
        /* a function with an empty parameter list is not a function
         * without one, foo instead of foo() is error 5 */
        sem_fail(s, SEM_ERR_ARGS, e->pos,
                 "%s has a parameter list, call it with arguments", name);
        return NULL;
    }

    Type ret = sem_ret_type(s, fn, e->pos);
    if (ret == TY_UNKNOWN)
        return NULL;

    /* it is a call, so codegen does not have to guess */
    e->kind = N_CALL;
    e->call.name = name;
    e->call.arg_lists.head = NULL;
    e->call.arg_lists.tail = NULL;
    e->type = ret;
    return e;
}

static Node* check_unary(Sem* s, Node* e)
{
    Node* operand = sem_check_expr(s, e->unary_op.operand);
    if (operand == NULL)
        return NULL;
    e->unary_op.operand = operand;

    switch (e->unary_op.op)
    {
    case TOKEN_MINUS:
        /* a unary operator applies to a number only and does not change
         * its type (Spec 3, p.8) */
        if (!sem_is_numeric(operand->type))
        {
            sem_fail(s, SEM_ERR_TYPE, e->pos, "unary - needs a number, not %s",
                     sem_type_name(operand->type));
            return NULL;
        }
        e->type = operand->type;
        return e;
    case TOKEN_NOT:
        if (operand->type != TY_BOOL)
        {
            sem_fail(s, SEM_ERR_TYPE, e->pos, "! needs Boolean, not %s",
                     sem_type_name(operand->type));
            return NULL;
        }
        e->type = TY_BOOL;
        return e;
    default:
        sem_fail(s, SEM_ERR_INTERNAL, e->pos, "unexpected unary operator");
        return NULL;
    }
}

/* Puts a conversion into the field slot, if one is needed */
static bool coerce_slot(Sem* s, Node** slot, Type want)
{
    Node* value = sem_coerce(s, *slot, want);
    if (value == NULL)
        return false;
    *slot = value;
    return true;
}

/* The type the operation runs in: when one operand is Double, the other
 * one is converted (Spec 3, p.8) */
static Type arith_type(Type left, Type right)
{
    return (left == TY_DOUBLE || right == TY_DOUBLE) ? TY_DOUBLE : TY_INT;
}

static Node* check_bin(Sem* s, Node* e)
{
    Node* left = sem_check_expr(s, e->bin_op.lhs);
    if (left == NULL)
        return NULL;
    e->bin_op.lhs = left;
    Node* right = sem_check_expr(s, e->bin_op.rhs);
    if (right == NULL)
        return NULL;
    e->bin_op.rhs = right;

    Type lt = left->type;
    Type rt = right->type;
    token_type_t op = e->bin_op.op;

    /* concatenation: the only case where + does not work on numbers. There
     * is no automatic conversion to String, so "a" + 1 is error 6
     * (Spec 3, p.8) */
    if (op == TOKEN_PLUS && lt == TY_STRING && rt == TY_STRING)
    {
        e->type = TY_STRING;
        return e;
    }

    switch (op)
    {
    case TOKEN_PLUS:
    case TOKEN_MINUS:
    case TOKEN_MUL:
    case TOKEN_DIV:
    {
        if (!sem_is_numeric(lt) || !sem_is_numeric(rt))
            break;
        /* the type of the operation has to be decided before any
         * conversion goes in, otherwise 5 / 2 would turn into a
         * fractional division (#49) */
        Type want = arith_type(lt, rt);
        if (!coerce_slot(s, &e->bin_op.lhs, want) ||
            !coerce_slot(s, &e->bin_op.rhs, want))
            return NULL;
        e->type = want;
        return e;
    }
    case TOKEN_LT:
    case TOKEN_LEQ:
    case TOKEN_GT:
    case TOKEN_GEQ:
    {
        /* two numbers, or two strings compared lexicographically
         * (Spec 3, p.8) */
        if (lt == TY_STRING && rt == TY_STRING)
        {
            e->type = TY_BOOL;
            return e;
        }
        if (!sem_is_numeric(lt) || !sem_is_numeric(rt))
            break;
        Type want = arith_type(lt, rt);
        if (!coerce_slot(s, &e->bin_op.lhs, want) ||
            !coerce_slot(s, &e->bin_op.rhs, want))
            return NULL;
        e->type = TY_BOOL;
        return e;
    }
    case TOKEN_EQ:
    case TOKEN_NEQ:
    {
        /* values of the same type, or two numbers (Spec 3, p.8) */
        if (sem_is_numeric(lt) && sem_is_numeric(rt))
        {
            Type want = arith_type(lt, rt);
            if (!coerce_slot(s, &e->bin_op.lhs, want) ||
                !coerce_slot(s, &e->bin_op.rhs, want))
                return NULL;
        }
        else if (lt != rt || lt == TY_UNKNOWN)
        {
            break;
        }
        e->type = TY_BOOL;
        return e;
    }
    case TOKEN_AND:
    case TOKEN_OR:
        /* the operands have to be Boolean (BOOLTHEN, Spec 5.2, p.10) */
        if (lt != TY_BOOL || rt != TY_BOOL)
            break;
        e->type = TY_BOOL;
        return e;
    default:
        sem_fail(s, SEM_ERR_INTERNAL, e->pos, "unexpected binary operator");
        return NULL;
    }

    sem_fail(s, SEM_ERR_TYPE, e->pos, "operands of type %s and %s do not match",
             sem_type_name(lt), sem_type_name(rt));
    return NULL;
}

/*
Member notation: first the four VALMEM members for that receiver type, then an
extension method of the type (EXTKW) (Spec 5.4 p.12, 5.9 p.16). A member that
is neither is an undefined function of that type, so error 3 (#190); wrong
arguments of a method that exists stay 5.
*/
static Node* check_member(Sem* s, Node* e)
{
    Node* recv = sem_check_expr(s, e->member.receiver);
    if (recv == NULL)
        return NULL;
    e->member.receiver = recv;

    const char* name = e->member.name;
    bool has_arg_lists = e->member.arg_lists.head != NULL;

    if (!has_arg_lists)
    {
        /* value members are written without an empty argument list, so
         * "abc".length() does not get through here */
        Type result = member_result(recv->type, name);
        if (result != TY_UNKNOWN)
        {
            e->type = result;
            return e;
        }
    }

    SymFunc* method = func_table_lookup_method(s->funcs, recv->type, name);
    if (method == NULL)
    {
        sem_fail(s, SEM_ERR_UNDEFINED, e->pos, "type %s has no member %s",
                 sem_type_name(recv->type), name);
        return NULL;
    }
    if (!check_args(s, e->pos, name, &e->member.arg_lists, method->param_lists))
        return NULL;

    Type ret = sem_ret_type(s, method, e->pos);
    if (ret == TY_UNKNOWN)
        return NULL;
    e->type = ret;
    return e;
}

/*
An if used as an expression (CONTROL, Spec 5.3, p.11): else is mandatory and
the results of both branches have to be of the same type, with an implicit
conversion if need be.
*/
static Node* check_if_expr(Sem* s, Node* e)
{
    if (!sem_check_cond(s, &e->if_expr.cond, "condition"))
        return NULL;
    if (e->if_expr.else_body == NULL)
    {
        sem_fail(s, SEM_ERR_TYPE, e->pos,
                 "if used as an expression needs else");
        return NULL;
    }

    bool then_returns = false;
    bool else_returns = false;
    if (!scope_stack_push(s->scopes))
    {
        sem_fail(s, SEM_ERR_INTERNAL, e->pos, "out of memory");
        return NULL;
    }
    Type then_type = sem_check_body(s, e->if_expr.then_body, &then_returns);
    scope_stack_pop(s->scopes);
    if (s->err != 0)
        return NULL;

    if (!scope_stack_push(s->scopes))
    {
        sem_fail(s, SEM_ERR_INTERNAL, e->pos, "out of memory");
        return NULL;
    }
    Type else_type = sem_check_body(s, e->if_expr.else_body, &else_returns);
    scope_stack_pop(s->scopes);
    if (s->err != 0)
        return NULL;

    if (then_returns || else_returns || then_type == TY_UNKNOWN ||
        else_type == TY_UNKNOWN)
    {
        sem_fail(s, SEM_ERR_TYPE, e->pos, "a branch of if has no value");
        return NULL;
    }

    Type result = then_type;
    if (then_type != else_type)
    {
        if (!sem_is_numeric(then_type) || !sem_is_numeric(else_type))
        {
            sem_fail(s, SEM_ERR_TYPE, e->pos,
                     "branches of if have types %s and %s",
                     sem_type_name(then_type), sem_type_name(else_type));
            return NULL;
        }
        result = arith_type(then_type, else_type);
        if (!sem_coerce_body_result(s, &e->if_expr.then_body, result) ||
            !sem_coerce_body_result(s, &e->if_expr.else_body, result))
            return NULL;
    }
    e->type = result;
    return e;
}

/*
An interpolated string (INTERPOLATEDS, Spec 5.6, p.13): every part is an
expression checked as anywhere else, so an undefined name is 3 and a bad
operation 6; its value is then converted the way toStr does it, which takes
any value. The result is a String.
*/
static Node* check_interp(Sem* s, Node* e)
{
    Node* prev = NULL;
    Node* part = e->interp.parts.head;
    while (part != NULL)
    {
        Node* next = part->next; /* a replaced part loses its next */
        Node* value = sem_check_expr(s, part);
        if (value == NULL)
            return NULL;
        if (!sem_is_value_type(value->type))
        {
            sem_fail(s, SEM_ERR_TYPE, value->pos,
                     "a value of type %s cannot be interpolated",
                     sem_type_name(value->type));
            return NULL;
        }
        if (value != part)
            list_replace(&e->interp.parts, prev, part, value);
        prev = value;
        part = next;
    }
    e->type = TY_STRING;
    return e;
}

/* --- the interface of the module --- */

bool sem_is_expr_kind(NodeKind kind)
{
    switch (kind)
    {
    case N_INT_LIT:
    case N_DOUBLE_LIT:
    case N_STRING_LIT:
    case N_BOOL_LIT:
    case N_IDENT:
    case N_BIN_OP:
    case N_UNARY_OP:
    case N_CALL:
    case N_MEMBER:
    case N_IF_EXPR:
    case N_CAST:
    case N_INTERP:
        return true;
    default:
        return false;
    }
}

Node* sem_check_call(Sem* s, Node* e)
{
    const char* name;
    List* args;
    if (e->kind == N_CALL)
    {
        name = e->call.name;
        args = &e->call.arg_lists;
    }
    else
    {
        name = e->call_stmt.name;
        args = &e->call_stmt.arg_lists;
    }

    const Builtin* builtin = builtin_find(name);
    if (builtin != NULL)
        return check_builtin(s, e, builtin, args);

    SymFunc* fn = func_table_lookup(s->funcs, name);
    if (fn == NULL)
    {
        sem_fail(s, SEM_ERR_UNDEFINED, e->pos, "undefined function %s", name);
        return NULL;
    }
    if (!check_args(s, e->pos, name, args, fn->param_lists))
        return NULL;

    Type ret = sem_ret_type(s, fn, e->pos);
    if (ret == TY_UNKNOWN)
        return NULL;
    e->type = ret;
    return e;
}

bool sem_check_cond(Sem* s, Node** slot, const char* what)
{
    Node* value = sem_check_expr(s, *slot);
    if (value == NULL)
        return false;
    *slot = value;
    if (value->type != TY_BOOL)
        return sem_fail(s, SEM_ERR_TYPE, value->pos,
                        "%s must be Boolean, not %s", what,
                        sem_type_name(value->type));
    return true;
}

Node* sem_check_expr(Sem* s, Node* e)
{
    if (s->err != 0 || e == NULL)
        return NULL;

    switch (e->kind)
    {
    case N_INT_LIT:
        e->type = TY_INT;
        return e;
    case N_DOUBLE_LIT:
        e->type = TY_DOUBLE;
        return e;
    case N_STRING_LIT:
        e->type = TY_STRING;
        return e;
    case N_BOOL_LIT:
        e->type = TY_BOOL; /* BOOLTHEN (Spec 5.2, p.10) */
        return e;
    case N_IDENT:
        return check_ident(s, e);
    case N_UNARY_OP:
        return check_unary(s, e);
    case N_BIN_OP:
        return check_bin(s, e);
    case N_CALL:
        return sem_check_call(s, e);
    case N_MEMBER:
        return check_member(s, e);
    case N_IF_EXPR:
        return check_if_expr(s, e);
    case N_CAST:
        /* the analysis inserted it itself, it is not checked twice */
        return e;
    case N_INTERP:
        return check_interp(s, e);
    default:
        sem_fail(s, SEM_ERR_INTERNAL, e->pos, "node %d is not an expression",
                 (int)e->kind);
        return NULL;
    }
}
