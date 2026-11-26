/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

#include "semantic.h"

#include "semantic_internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
Semantic analysis in two passes (Spec 2.3, p.6: a function may be called
before its lexical definition and mutual recursion is supported too):

  1. the first pass collects the signatures of every function and extension
     method into the FuncTable and checks what the headers alone decide -
     duplicate names, the single function marked @main, unique parameter
     names,
  2. the second pass checks the bodies, keeps the scopes of the local
     variables and fills in the return type of a function that has none in
     its header.

Between them the call graph is searched for cycles: an annotation is
mandatory for every function in one, direct or indirect (#170).

A return type that is not annotated is filled in on demand: when a body
needs the return type of a function that does not have one yet, that
function's body is checked first. There is no fixed point iteration - thanks
to the check above no cycle is ever met without an annotation, and if one
were, it is error 6, never "try again" (#42).
*/

/* --- errors and types --- */

/*
 * AI review:
 *   prompt: "Find every place in semantic.c and semantic_expr.c where one
 *   construct can trigger two different error codes. For each, say which
 *   code the analysis reports and which one the specification requires."
 */
bool sem_fail(Sem* s, int code, Pos pos, const char* fmt, ...)
{
    /* the first error is the one that counts, translation ends there */
    if (s->err != 0)
        return false;
    s->err = code;

    /* The format is as ad hoc as the lexical error in main.c; once the team
     * has one shared reporter, this moves there (#36). */
    fprintf(stderr, "semantic error %d at line %d, col %d: ", code, pos.line,
            pos.col);
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
    return false;
}

const char* sem_type_name(Type type)
{
    switch (type)
    {
    case TY_INT:
        return "Int";
    case TY_DOUBLE:
        return "Double";
    case TY_STRING:
        return "String";
    case TY_UNIT:
        return "Unit";
    case TY_BOOL:
        return "Boolean";
    default:
        return "?";
    }
}

bool sem_is_numeric(Type type)
{
    return type == TY_INT || type == TY_DOUBLE;
}

bool sem_is_value_type(Type type)
{
#if SEM_HAVE_BOOLTHEN
    return type != TY_UNKNOWN;
#else
    /* without BOOLTHEN Boolean is only the internal type of a relational
     * result and cannot be stored, passed or returned (Spec 3, p.8) */
    return type != TY_UNKNOWN && type != TY_BOOL;
#endif
}

bool sem_assignable(Type target, Type src)
{
    if (target == TY_UNKNOWN || src == TY_UNKNOWN)
        return false;
    if (target == src)
        return true;
    /* the one implicit conversion of the language; a Double where an Int
     * is expected is an error (Spec 1.3, p.4) */
    return target == TY_DOUBLE && src == TY_INT;
}

Node* sem_coerce(Sem* s, Node* e, Type want)
{
    if (e->type == want)
        return e;

    Node* cast = ast_new(N_CAST, e->pos.line, e->pos.col);
    if (cast == NULL)
    {
        sem_fail(s, SEM_ERR_INTERNAL, e->pos, "out of memory");
        return NULL;
    }
    cast->cast.from = e->type;
    cast->cast.to = want;
    cast->cast.operand = e;
    cast->type = want;
    e->next = NULL; /* in a list the cast replaces e */
    return cast;
}

Node* sem_convert(Sem* s, Node* e, Type want, int code, const char* what)
{
    Node* value = sem_check_expr(s, e);
    if (value == NULL)
        return NULL;
    if (!sem_assignable(want, value->type))
    {
        sem_fail(s, code, value->pos, "%s is %s, expected %s", what,
                 sem_type_name(value->type), sem_type_name(want));
        return NULL;
    }
    return sem_coerce(s, value, want);
}

/* --- scopes --- */

static bool define_var(Sem* s, SymVar var, Pos pos)
{
    switch (scope_stack_define(s->scopes, var))
    {
    case SYMTABLE_OK:
        return true;
    case SYMTABLE_ERR_REDEFINED:
        /* the scope stack handles shadowing itself, it reports a
         * duplicate only within one scope (Spec 2.2, p.5) */
        return sem_fail(s, SEM_ERR_REDEFINED, pos,
                        "%s is already defined in this block", var.name);
    default:
        return sem_fail(s, SEM_ERR_INTERNAL, pos, "out of memory");
    }
}

/* --- statements --- */

static Type check_stmt(Sem* s, Node* st, bool* returns);

/*
A variable definition (#47). The initializer is checked BEFORE the record
goes into the scope: at the point of its own initialization the new variable
is not visible yet, it is visible from its definition to the end of the block
(Spec 2.2, p.5). That is why val x = x finds the outer x, and why it is error
3 when there is none (#43).
*/
static bool check_var_def(Sem* s, Node* st)
{
    Node* init = sem_check_expr(s, st->var_def.init);
    if (init == NULL)
        return false;

    Type type;
    if (st->var_def.has_annotation)
    {
        /* the resulting type is the annotated one, not the inferred one:
         * val x: Double = 5 is a Double for a later assignment and for
         * codegen as well */
        type = st->var_def.ann_type;
        if (!sem_assignable(type, init->type))
            return sem_fail(s, SEM_ERR_TYPE, init->pos,
                            "cannot initialize %s with %s", sem_type_name(type),
                            sem_type_name(init->type));
        init = sem_coerce(s, init, type);
        if (init == NULL)
            return false;
    }
    else
    {
        type = init->type;
        if (type == TY_UNKNOWN)
            return sem_fail(s, SEM_ERR_TYPE, st->pos,
                            "cannot infer the type of %s", st->var_def.name);
    }
    st->var_def.init = init;

    if (!sem_is_value_type(type))
        return sem_fail(s, SEM_ERR_TYPE, st->pos,
                        "a value of type %s cannot be stored",
                        sem_type_name(type));
    st->type = type;

    SymVar var = {
        .name = st->var_def.name, .type = type, .is_var = st->var_def.is_var
    };
    return define_var(s, var, st->pos);
}

/* An assignment (#50). Whether the target is modifiable is read from the
 * table, not from the AST - a formal parameter and the control variable of a
 * for carry no such flag there. */
static bool check_assign(Sem* s, Node* st)
{
    SymVar* var = scope_stack_lookup(s->scopes, st->assign.name);
    if (var == NULL)
        return sem_fail(s, SEM_ERR_UNDEFINED, st->pos, "undefined variable %s",
                        st->assign.name);
    /* 7 is checked before the type: the higher code wins (Spec 6, p.18), so
     * val x: Int = 1; x = "a" is 7, not 6 */
    if (!var->is_var)
        return sem_fail(s, SEM_ERR_IMMUTABLE, st->pos, "%s is not modifiable",
                        var->name);

    Node* value = sem_convert(s, st->assign.value, var->type, SEM_ERR_TYPE,
                              "assigned value");
    if (value == NULL)
        return false;
    st->assign.value = value;
    return true;
}

/*
The return statement (#48c). How the codes split up:
  - a bare return is allowed only in a function with an explicit Unit return
    type, otherwise it is a return that is not allowed, i.e. 10 (Spec 2.3 p.6
    rule 1, 6 p.18),
  - a return with a value in a function without an annotation is 6, because
    an annotation is mandatory as soon as a return occurs (Spec 2.3, p.6),
  - an incompatible type of the value is 6.
*/
/*
 * AI review:
 *   prompt: "Write small IFJ26 functions that exercise each of rules 1 to 4
 *   of Spec 2.3 (bare return, return with a value in a Unit function, no
 *   annotation, an if as the last statement). For each, give the error
 *   code check_return and check_fn_body produce and the one the
 *   specification requires."
 */
static bool check_return(Sem* s, Node* st)
{
    SymFunc* fn = s->fn;
    if (fn == NULL)
        return sem_fail(s, SEM_ERR_INTERNAL, st->pos, "return outside a body");

    if (st->return_stmt.value == NULL)
    {
        if (!fn->has_ret_type || fn->ret_type != TY_UNIT)
            return sem_fail(s, SEM_ERR_OTHER, st->pos,
                            "a bare return needs an explicit Unit return type");
        return true;
    }

    if (!fn->has_ret_type)
        return sem_fail(s, SEM_ERR_TYPE, st->pos,
                        "%s contains return and needs a return type annotation",
                        fn->name);

    if (fn->ret_type == TY_UNIT)
    {
        /* rule 4: in a Unit function the returned value is evaluated and
         * thrown away, return included, so return 5 is fine here */
        Node* value = sem_check_expr(s, st->return_stmt.value);
        if (value == NULL)
            return false;
        st->return_stmt.value = value;
        return true;
    }

    Node* value = sem_convert(s, st->return_stmt.value, fn->ret_type,
                              SEM_ERR_TYPE, "returned value");
    if (value == NULL)
        return false;
    st->return_stmt.value = value;
    return true;
}

static Type check_if_stmt(Sem* s, Node* st, bool* returns)
{
    if (!sem_check_cond(s, &st->if_stmt.cond, "the condition of if"))
        return TY_UNKNOWN;

    bool then_returns = false;
    Type then_type = sem_check_branch(s, st->if_stmt.then_body, &then_returns);
    if (s->err != 0)
        return TY_UNKNOWN;

    /* for judging the result a missing else (BOOLTHEN) behaves as a branch
     * with () (Spec 2.3, p.6, rule 3) */
    bool else_returns = false;
    Type else_type = TY_UNIT;
    if (st->if_stmt.else_body != NULL)
    {
        else_type = sem_check_branch(s, st->if_stmt.else_body, &else_returns);
        if (s->err != 0)
            return TY_UNKNOWN;
    }

    *returns = then_returns && else_returns;
    if (*returns)
        return TY_UNKNOWN; /* the result of the body is not used any more */

    /*
    Rule 3: the body of a function may end with an if used as a statement
    only when the results of all its branches are Unit (or a branch ends
    with a return, or the return type is explicitly Unit - check_fn_body
    judges those).
    */
    if ((then_returns || then_type == TY_UNIT) &&
        (else_returns || else_type == TY_UNIT))
        return TY_UNIT;

    /*
    Rule 3 holds only when the if is not an expression: with CONTROL an if
    with else is one (Spec 5.3, p.11), and its result is the value of the
    branch taken (#189). A branch ending with a return gives no value, the
    others have to agree on the type, Int and Double meeting in Double.
    Otherwise the block has no usable result, which is what TY_UNKNOWN says
    here; for the body of a loop such a value is simply thrown away.
    */
    if (st->if_stmt.else_body == NULL)
        return TY_UNKNOWN;
    if (then_returns)
        return else_type;
    if (else_returns)
        return then_type;
    if (then_type == else_type)
        return then_type;
    if (sem_is_numeric(then_type) && sem_is_numeric(else_type))
        return TY_DOUBLE;
    return TY_UNKNOWN;
}

static bool check_while(Sem* s, Node* st)
{
    if (!sem_check_cond(s, &st->while_stmt.cond, "the condition of while"))
        return false;
    /* the values from the body of a loop do not carry over into the result
     * of the enclosing block (Spec 2.3, p.6, rule 2), so the result of the
     * body is thrown away */
    bool returns = false;
    sem_check_branch(s, st->while_stmt.body, &returns);
    return s->err == 0;
}

/* A bound or the step of a range: an expression of type Int, with no
 * conversion from Double (Spec 5.3, p.11) */
static bool check_bound(Sem* s, Node** slot, const char* what)
{
    Node* value = sem_check_expr(s, *slot);
    if (value == NULL)
        return false;
    *slot = value;
    if (value->type != TY_INT)
        return sem_fail(s, SEM_ERR_TYPE, value->pos, "%s must be Int, not %s",
                        what, sem_type_name(value->type));
    return true;
}

static bool check_for(Sem* s, Node* st)
{
    if (!check_bound(s, &st->for_stmt.from, "the lower bound of a range") ||
        !check_bound(s, &st->for_stmt.to, "the upper bound of a range"))
        return false;
    if (st->for_stmt.step != NULL)
    {
        if (!check_bound(s, &st->for_stmt.step, "the step of a range"))
            return false;
        /* the step is checked for not being zero only when it is a
         * literal, for a more involved expression the generated code
         * ends in runtime error 40 instead (Spec 5.3, p.11) */
        Node* step = st->for_stmt.step;
        if (step->kind == N_INT_LIT && step->int_lit.value == 0)
            return sem_fail(s, SEM_ERR_OTHER, step->pos,
                            "the step of a range must not be zero");
    }

    if (!scope_stack_push(s->scopes))
        return sem_fail(s, SEM_ERR_INTERNAL, st->pos, "out of memory");

    /* the control variable is a new non-modifiable Int valid in the body of
     * the loop (Spec 5.3, p.11), and it shares the scope with that body
     * (#44) */
    SymVar var = {.name = st->for_stmt.name, .type = TY_INT, .is_var = false};
    bool ok = define_var(s, var, st->pos);

    for (Node* guard = st->for_stmt.guards.head; ok && guard != NULL;
         guard = guard->next)
    {
        /* a guard has to be Boolean (Spec 5.3, p.11); no conversion is
         * ever inserted there, so the node stays as it was in the list */
        Node* value = sem_check_expr(s, guard);
        if (value == NULL)
            ok = false;
        else if (value->type != TY_BOOL)
            ok = sem_fail(s, SEM_ERR_TYPE, value->pos,
                          "a guard of for must be Boolean, not %s",
                          sem_type_name(value->type));
    }

    if (ok)
    {
        bool returns = false;
        sem_check_body(s, st->for_stmt.body, &returns);
        ok = s->err == 0;
    }
    scope_stack_pop(s->scopes);
    return ok;
}

/* Checks one statement and returns the type of its result by rule 2
 * (Spec 2.3, p.6) */
static Type check_stmt(Sem* s, Node* st, bool* returns)
{
    switch (st->kind)
    {
    case N_VAR_DEF:
        /* a block ending with a variable definition results in () */
        return check_var_def(s, st) ? TY_UNIT : TY_UNKNOWN;
    case N_ASSIGN:
        return check_assign(s, st) ? TY_UNIT : TY_UNKNOWN;
    case N_EXPR_STMT:
        {
            Node* value = sem_check_expr(s, st->expr_stmt.expr);
            if (value == NULL)
                return TY_UNKNOWN;
            st->expr_stmt.expr = value;
            st->type = value->type;
            return value->type;
        }
    case N_CALL_STMT:
        if (sem_check_call(s, st) == NULL)
            return TY_UNKNOWN;
        return st->type;
    case N_RETURN_STMT:
        *returns = true;
        check_return(s, st);
        /* the function ends here, the result of the body is not used */
        return TY_UNKNOWN;
    case N_IF_STMT:
        return check_if_stmt(s, st, returns);
    case N_WHILE_STMT:
        /* a block ending with a loop results in () */
        return check_while(s, st) ? TY_UNIT : TY_UNKNOWN;
    case N_FOR_STMT:
        return check_for(s, st) ? TY_UNIT : TY_UNKNOWN;
    default:
        if (sem_is_expr_kind(st->kind))
        {
            /* an expression as a statement (Spec 2.1, p.5) */
            Node* value = sem_check_expr(s, st);
            return value == NULL ? TY_UNKNOWN : value->type;
        }
        sem_fail(s, SEM_ERR_INTERNAL, st->pos, "node %d is not a statement",
                 (int)st->kind);
        return TY_UNKNOWN;
    }
}

/* --- bodies --- */

Type sem_check_body(Sem* s, Node* body, bool* returns)
{
    *returns = false;
    if (s->err != 0)
        return TY_UNKNOWN;
    if (body == NULL)
    {
        /* a block always has to have a body, an empty one is written as ()
         * (Spec 2.1, p.5) */
        Pos pos = {0, 0};
        sem_fail(s, SEM_ERR_INTERNAL, pos, "a body is missing");
        return TY_UNKNOWN;
    }
    if (body->kind != N_BLOCK)
        return check_stmt(s, body, returns); /* a one line body */

    Type result = TY_UNIT;
    for (Node* st = body->block.stmts.head; st != NULL; st = st->next)
    {
        bool stmt_returns = false;
        result = check_stmt(s, st, &stmt_returns);
        if (s->err != 0)
            return TY_UNKNOWN;
        /* the checks apply to unreachable code too (Spec p.7), so the
         * walk goes on past a return; the value after it is not used */
        if (stmt_returns)
            *returns = true;
    }
    body->type = result;
    return result;
}

Type sem_check_branch(Sem* s, Node* body, bool* returns)
{
    if (!scope_stack_push(s->scopes))
    {
        Pos pos = body != NULL ? body->pos : (Pos){0, 0};
        sem_fail(s, SEM_ERR_INTERNAL, pos, "out of memory");
        return TY_UNKNOWN;
    }
    Type type = sem_check_body(s, body, returns);
    scope_stack_pop(s->scopes);
    return type;
}

/*
Only a statement that is an expression or a call carries a value. So that it
can be wrapped in a conversion even while it sits in a list of statements,
the node changes in place: it becomes an N_EXPR_STMT holding a copy of the
original node inside the conversion, which leaves every next link of the list
as it was.
*/
static bool coerce_stmt_value(Sem* s, Node* st, Type want)
{
    if (st->kind == N_EXPR_STMT)
    {
        Node* value = sem_coerce(s, st->expr_stmt.expr, want);
        if (value == NULL)
            return false;
        st->expr_stmt.expr = value;
        st->type = want;
        return true;
    }
    if (st->kind == N_IF_STMT)
    {
        /* an if with a value (CONTROL) converts in each of its branches */
        if (!sem_coerce_body_result(s, &st->if_stmt.then_body, want) ||
            !sem_coerce_body_result(s, &st->if_stmt.else_body, want))
            return false;
        st->type = want;
        return true;
    }
    if (st->kind != N_CALL_STMT && !sem_is_expr_kind(st->kind))
        return true; /* a definition, an assignment and a loop carry no value */

    Node* value = ast_new(st->kind, st->pos.line, st->pos.col);
    if (value == NULL)
        return sem_fail(s, SEM_ERR_INTERNAL, st->pos, "out of memory");
    *value = *st;
    value->next = NULL;
    if (value->kind == N_CALL_STMT)
        value->kind = N_CALL; /* the same fields, only as an expression */

    Node* cast = sem_coerce(s, value, want);
    if (cast == NULL)
        return false;
    st->kind = N_EXPR_STMT;
    st->expr_stmt.expr = cast;
    st->type = want;
    return true;
}

bool sem_coerce_body_result(Sem* s, Node** body, Type want)
{
    Node* node = *body;
    if (node == NULL)
        return true;

    if (node->kind == N_BLOCK)
    {
        Node* last = node->block.stmts.tail;
        if (last == NULL)
            return true;
        if (!coerce_stmt_value(s, last, want))
            return false;
        node->type = want;
        return true;
    }
    if (!sem_is_expr_kind(node->kind))
        return coerce_stmt_value(s, node, want);

    /* the one line body is an expression, the whole node is replaced */
    Node* value = sem_coerce(s, node, want);
    if (value == NULL)
        return false;
    *body = value;
    return true;
}

/* --- the first pass: signatures (#42) --- */

/* The parameter at index, counted across all the lists of the function;
 * NULL past the last one */
static const Node* param_at(const List* lists, size_t index)
{
    for (const Node* list = lists->head; list != NULL; list = list->next)
    {
        for (const Node* param = list->param_list.params.head; param != NULL;
             param = param->next)
        {
            if (index == 0)
                return param;
            index--;
        }
    }
    return NULL;
}

/*
Parameter names have to be unique across all the lists of one function
(PARAMLISTS, Spec 5.10, p.17). A function has a handful of parameters in
practice, so comparing each with each is cheaper and plainer than a helper
table.
*/
static bool check_param_names(Sem* s, const List* lists)
{
    for (size_t i = 0;; i++)
    {
        const Node* a = param_at(lists, i);
        if (a == NULL)
            return true;
        if (!sem_is_value_type(a->param.type))
            return sem_fail(s, SEM_ERR_TYPE, a->pos,
                            "a parameter cannot have type %s",
                            sem_type_name(a->param.type));
        for (size_t j = i + 1;; j++)
        {
            const Node* b = param_at(lists, j);
            if (b == NULL)
                break;
            if (strcmp(a->param.name, b->param.name) == 0)
                return sem_fail(s, SEM_ERR_REDEFINED, b->pos,
                                "parameter %s is defined twice", b->param.name);
        }
    }
}

/*
The field in which a definition holds its body. The address is returned, not
the body itself: a one line body may be replaced by a conversion, and that
has to show up in the AST codegen reads - the record in the table is only the
way to get there (#49).
*/
static Node** fn_body(SymFunc* fn)
{
    if (fn->def->kind == N_FUNC_DEF)
        return &fn->def->func_def.body;
    return &fn->def->ext_method.body;
}

/*
The field in which a definition holds its return type. Codegen takes
func_def.ret_type as the final return type and infers nothing itself
(codegen.c, Calling convention), so an inferred type has to be written here
as well, not only into the record in the table. has_ret_type stays as the
parser wrote it - it says what the header held, and inference does not change
that.
*/
static Type* fn_ret_type(SymFunc* fn)
{
    if (fn->def->kind == N_FUNC_DEF)
        return &fn->def->func_def.ret_type;
    return &fn->def->ext_method.ret_type;
}

/* Builds a SymFunc out of the definition and inserts it into the table;
 * recv is the N_PARAM node of the receiver for an extension method, else
 * NULL */
static bool collect_signature(Sem* s, Node* def, const Node* recv)
{
    SymFunc fn = {0};
    if (def->kind == N_FUNC_DEF)
    {
        fn.name = def->func_def.name;
        fn.param_lists = &def->func_def.param_lists;
        fn.has_ret_type = def->func_def.has_ret_type;
        fn.ret_type = TY_UNKNOWN;
        if (fn.has_ret_type)
            fn.ret_type = def->func_def.ret_type;
        fn.is_main = def->func_def.is_main;
        fn.def = def;
    }
    else if (def->kind == N_EXT_METHOD && recv != NULL)
    {
        fn.name = def->ext_method.name;
        fn.param_lists = &def->ext_method.param_lists;
        fn.has_ret_type = def->ext_method.has_ret_type;
        fn.ret_type = TY_UNKNOWN;
        if (fn.has_ret_type)
            fn.ret_type = def->ext_method.ret_type;
        fn.def = def;
        fn.is_method = true;
        fn.receiver = recv->param.type;
        fn.recv = recv;
    }
    else
    {
        return sem_fail(s, SEM_ERR_INTERNAL, def->pos,
                        "node %d is not a definition", (int)def->kind);
    }

    if (*fn_body(&fn) == NULL)
        return sem_fail(s, SEM_ERR_INTERNAL, def->pos, "%s has no body",
                        fn.name);
    if (fn.has_ret_type && !sem_is_value_type(fn.ret_type))
        return sem_fail(s, SEM_ERR_TYPE, def->pos, "%s cannot return %s",
                        fn.name, sem_type_name(fn.ret_type));
    if (!check_param_names(s, fn.param_lists))
        return false;

    switch (func_table_insert(s->funcs, fn))
    {
    case SYMTABLE_OK:
        return true;
    case SYMTABLE_ERR_REDEFINED:
        /* overloading is not supported (Spec 2.3, p.6); for methods the
         * name is unique only within one receiver type (Spec 5.9, p.16),
         * which the table itself already tells apart */
        return sem_fail(s, SEM_ERR_REDEFINED, def->pos, "%s is already defined",
                        fn.name);
    default:
        return sem_fail(s, SEM_ERR_INTERNAL, def->pos, "out of memory");
    }
}

/*
The function marked @main (#46): exactly one, with no parameter and with Unit
as its result type (Spec 2, p.4). The form without parentheses (PARAMLISTS)
is allowed - it does satisfy "must have no parameter"; the specification does
not cover that combination. Their number is reported from here only, so that
it is not checked in two places.
*/
static bool collect_main(Sem* s, Node* def, size_t* count)
{
    if (!def->func_def.is_main)
        return true;

    (*count)++;
    if (*count > 1)
        return sem_fail(s, SEM_ERR_REDEFINED, def->pos,
                        "more than one function is marked @main");
    if (param_at(&def->func_def.param_lists, 0) != NULL)
        return sem_fail(s, SEM_ERR_ARGS, def->pos,
                        "a function marked @main must have no parameter");
    if (def->func_def.has_ret_type && def->func_def.ret_type != TY_UNIT)
        return sem_fail(s, SEM_ERR_TYPE, def->pos,
                        "a function marked @main must return Unit");
    return true;
}

static bool collect_signatures(Sem* s, Node* program)
{
    size_t mains = 0;
    for (Node* item = program->program.items.head; item != NULL;
         item = item->next)
    {
        if (item->kind == N_FUNC_DEF)
        {
            if (!collect_main(s, item, &mains) ||
                !collect_signature(s, item, NULL))
                return false;
            continue;
        }
        if (item->kind != N_EXT_BLOCK)
            return sem_fail(s, SEM_ERR_INTERNAL, item->pos,
                            "node %d is not a top level definition",
                            (int)item->kind);

        /* the receiver takes the form of a single explicitly typed
         * parameter (Spec 5.9, p.16) */
        const Node* recv = item->ext_block.receiver;
        if (recv == NULL || recv->kind != N_PARAM)
            return sem_fail(s, SEM_ERR_INTERNAL, item->pos,
                            "extension has no typed receiver");
        if (!sem_is_value_type(recv->param.type))
            return sem_fail(s, SEM_ERR_TYPE, recv->pos, "%s cannot be extended",
                            sem_type_name(recv->param.type));
        for (Node* method = item->ext_block.methods.head; method != NULL;
             method = method->next)
        {
            if (!collect_signature(s, method, recv))
                return false;
        }
    }

    if (mains == 0)
        return sem_fail(s, SEM_ERR_UNDEFINED, program->pos,
                        "no function is marked @main");
    return true;
}

/* --- the second pass: bodies --- */

/**
 * @brief Callback for a function called in a body.
 *
 * walk_callees calls it for every called function, for_each_function for
 * every function of the program.
 *
 * @param s      state of the analysis
 * @param callee the function, never NULL
 * @param ctx    the caller's own state, passed through unchanged
 * @return false on an error, which ends the walk
 */
typedef bool (*CalleeVisit)(Sem* s, SymFunc* callee, void* ctx);

static bool walk_callees(Sem* s, const Node* node, CalleeVisit visit,
                         void* ctx);

/**
 * @brief Visits the user function of the given name.
 *
 * A name that is not in the table is not an error here: it may be a local
 * variable or a built-in function, the check of the body decides that.
 *
 * @param s     state of the analysis
 * @param name  name used in the body
 * @param visit called for the function when there is one
 * @param ctx   passed to visit
 * @return the result of visit, true when there is no such function
 */
static bool visit_name(Sem* s, const char* name, CalleeVisit visit, void* ctx)
{
    SymFunc* fn = func_table_lookup(s->funcs, name);
    if (fn == NULL)
        return true;
    return visit(s, fn, ctx);
}

/**
 * @brief Visits the extension methods a member call may mean.
 *
 * The type of the receiver is not known before the body is checked, so the
 * method of that name is taken for every receiver type; there are five of
 * them.
 *
 * @param s     state of the analysis
 * @param name  name of the member
 * @param visit called for every method of that name
 * @param ctx   passed to visit
 * @return false as soon as visit returns false
 */
static bool visit_member(Sem* s, const char* name, CalleeVisit visit,
                         void* ctx)
{
    for (int i = 0; i < TY_UNKNOWN; i++)
    {
        SymFunc* method = func_table_lookup_method(s->funcs, (Type)i, name);
        if (method != NULL && !visit(s, method, ctx))
            return false;
    }
    return true;
}

/**
 * @brief walk_callees for every node of a list.
 *
 * @return false as soon as one of the walks fails
 */
static bool walk_each(Sem* s, const List* list, CalleeVisit visit, void* ctx)
{
    for (const Node* item = list->head; item != NULL; item = item->next)
    {
        if (!walk_callees(s, item, visit, ctx))
            return false;
    }
    return true;
}

/**
 * @brief Calls visit for every function called in the subtree.
 *
 * Annotated or not, what to do with the function is up to visit. Filling in
 * the return types (resolve_visit) happens before the scope of that body is
 * opened, so no body is ever checked nested inside another one - the inner
 * body would see the local variables of the outer one.
 *
 * @param s     state of the analysis
 * @param node  body or a part of it, may be NULL
 * @param visit called for every called function
 * @param ctx   passed to visit
 * @return false when visit failed or an error was already reported
 */
static bool walk_callees(Sem* s, const Node* node, CalleeVisit visit, void* ctx)
{
    if (node == NULL || s->err != 0)
        return s->err == 0;

    switch (node->kind)
    {
    case N_IDENT:
        return visit_name(s, node->ident.name, visit, ctx);
    case N_CALL:
        return visit_name(s, node->call.name, visit, ctx) &&
               walk_each(s, &node->call.arg_lists, visit, ctx);
    case N_CALL_STMT:
        return visit_name(s, node->call_stmt.name, visit, ctx) &&
               walk_each(s, &node->call_stmt.arg_lists, visit, ctx);
    case N_MEMBER:
        return visit_member(s, node->member.name, visit, ctx) &&
               walk_callees(s, node->member.receiver, visit, ctx) &&
               walk_each(s, &node->member.arg_lists, visit, ctx);
    case N_ARG_LIST:
        return walk_each(s, &node->arg_list.args, visit, ctx);
    case N_BLOCK:
        return walk_each(s, &node->block.stmts, visit, ctx);
    case N_VAR_DEF:
        return walk_callees(s, node->var_def.init, visit, ctx);
    case N_ASSIGN:
        return walk_callees(s, node->assign.value, visit, ctx);
    case N_EXPR_STMT:
        return walk_callees(s, node->expr_stmt.expr, visit, ctx);
    case N_RETURN_STMT:
        return walk_callees(s, node->return_stmt.value, visit, ctx);
    case N_IF_STMT:
        return walk_callees(s, node->if_stmt.cond, visit, ctx) &&
               walk_callees(s, node->if_stmt.then_body, visit, ctx) &&
               walk_callees(s, node->if_stmt.else_body, visit, ctx);
    case N_IF_EXPR:
        return walk_callees(s, node->if_expr.cond, visit, ctx) &&
               walk_callees(s, node->if_expr.then_body, visit, ctx) &&
               walk_callees(s, node->if_expr.else_body, visit, ctx);
    case N_WHILE_STMT:
        return walk_callees(s, node->while_stmt.cond, visit, ctx) &&
               walk_callees(s, node->while_stmt.body, visit, ctx);
    case N_FOR_STMT:
        return walk_callees(s, node->for_stmt.from, visit, ctx) &&
               walk_callees(s, node->for_stmt.to, visit, ctx) &&
               walk_callees(s, node->for_stmt.step, visit, ctx) &&
               walk_each(s, &node->for_stmt.guards, visit, ctx) &&
               walk_callees(s, node->for_stmt.body, visit, ctx);
    case N_BIN_OP:
        return walk_callees(s, node->bin_op.lhs, visit, ctx) &&
               walk_callees(s, node->bin_op.rhs, visit, ctx);
    case N_UNARY_OP:
        return walk_callees(s, node->unary_op.operand, visit, ctx);
    case N_CAST:
        return walk_callees(s, node->cast.operand, visit, ctx);
    case N_INTERP:
        return walk_each(s, &node->interp.parts, visit, ctx);
    default:
        /* literals and the nodes that cannot occur in a body */
        return true;
    }
}

/**
 * @brief CalleeVisit that infers the return type of a called function.
 *
 * Goes into the body of the called function when its return type is not in
 * its header and has not been inferred yet. sem_check_function recognizes a
 * cycle by the resolving flag (#42).
 *
 * @param ctx unused
 * @return false on an error in the body of callee
 */
static bool resolve_visit(Sem* s, SymFunc* callee, void* ctx)
{
    (void)ctx;
    if (callee->has_ret_type)
        return true;
    return sem_check_function(s, callee);
}

/*
A return type annotation is mandatory for every function in a call cycle,
direct or indirect (Spec 2.3, p.6). The inference cannot tell that on its own:
a cycle that passes through an annotated function is never entered (#170).
So the call graph is searched for its strongly connected components by
Tarjan's algorithm - a component of more than one function is a cycle, a
single function is one only when it calls itself.
*/

/** @brief State of Tarjan's search, the ctx of scc_edge and scc_root */
typedef struct
{
    SymFunc* caller; /**< function whose body is being walked */
    int next_index;  /**< scc_index of the next function visited */
    SymFunc** stack; /**< functions of the components not closed yet */
    size_t top;      /**< number of functions on the stack */
} Tarjan;

static bool scc_connect(Sem* s, SymFunc* fn, Tarjan* t);

/**
 * @brief Reports that fn is in a call cycle without a return type.
 *
 * @return false, so it can be returned straight away
 */
static bool fail_cycle(Sem* s, const SymFunc* fn)
{
    return sem_fail(s, SEM_ERR_TYPE, fn->def->pos,
                    "%s needs a return type annotation, it is part of a call "
                    "cycle",
                    fn->name);
}

/**
 * @brief CalleeVisit for the call graph edge from t->caller to callee.
 *
 * An unvisited callee is visited and passes its scc_low to the caller; a
 * callee still on the stack is in the caller's component, so its scc_index
 * lowers the caller's scc_low. A call of the function itself is direct
 * recursion and is decided right here.
 *
 * @param s      state of the analysis
 * @param callee the called function
 * @param ctx    the Tarjan state
 * @return false on an error
 */
static bool scc_edge(Sem* s, SymFunc* callee, void* ctx)
{
    Tarjan* t = ctx;
    SymFunc* caller = t->caller;

    if (callee == caller)
    {
        /* direct recursion, the one cycle a component cannot show */
        if (!caller->has_ret_type)
            return fail_cycle(s, caller);
        return true;
    }

    if (callee->scc_index == 0)
    {
        if (!scc_connect(s, callee, t))
            return false;
        if (callee->scc_low < caller->scc_low)
            caller->scc_low = callee->scc_low;
    }
    else if (callee->on_stack && callee->scc_index < caller->scc_low)
    {
        /* its component is still open, so it is one with the caller's; a
         * closed component is not part of any cycle through the caller */
        caller->scc_low = callee->scc_index;
    }
    return true;
}

/**
 * @brief Visits fn and closes its component when fn is its root.
 *
 * The functions called in the body are visited first (scc_edge). When
 * fn->scc_low stays fn->scc_index, fn is the root of a strongly connected
 * component and the component is popped off the stack; one of more than one
 * function is a call cycle.
 *
 * @param s  state of the analysis
 * @param fn an unvisited function
 * @param t  the Tarjan state
 * @return false on an error, error 6 for a function of a cycle without a
 *         return type
 */
static bool scc_connect(Sem* s, SymFunc* fn, Tarjan* t)
{
    fn->scc_index = fn->scc_low = t->next_index++;
    t->stack[t->top++] = fn;
    fn->on_stack = true;

    SymFunc* outer = t->caller;
    t->caller = fn;
    bool ok = walk_callees(s, *fn_body(fn), scc_edge, t);
    t->caller = outer;
    if (!ok)
        return false;

    if (fn->scc_low != fn->scc_index)
        return true;

    /* the whole component comes off the stack before anything is
     * reported */
    size_t size = 0;
    SymFunc* untyped = NULL;
    SymFunc* w;
    do
    {
        w = t->stack[--t->top];
        w->on_stack = false;
        size++;
        if (!w->has_ret_type)
            untyped = w;
    } while (w != fn);

    if (size > 1 && untyped != NULL)
        return fail_cycle(s, untyped);
    return true;
}

/**
 * @brief Calls visit for every function and extension method of the program.
 *
 * In source order. The FuncTable cannot be walked, so this goes through the
 * definitions and looks each of them up.
 *
 * @param s       state of the analysis, after the first pass
 * @param program N_PROGRAM
 * @param visit   called for every function
 * @param ctx     passed to visit
 * @return false as soon as visit fails, or for a definition missing from the
 *         table (error 99)
 */
static bool for_each_function(Sem* s, Node* program, CalleeVisit visit,
                              void* ctx)
{
    for (Node* item = program->program.items.head; item != NULL;
         item = item->next)
    {
        if (item->kind == N_FUNC_DEF)
        {
            SymFunc* fn = func_table_lookup(s->funcs, item->func_def.name);
            if (fn == NULL)
                return sem_fail(s, SEM_ERR_INTERNAL, item->pos,
                                "%s is missing from the table",
                                item->func_def.name);
            if (!visit(s, fn, ctx))
                return false;
            continue;
        }

        Type receiver = item->ext_block.receiver->param.type;
        for (Node* method = item->ext_block.methods.head; method != NULL;
             method = method->next)
        {
            SymFunc* fn = func_table_lookup_method(s->funcs, receiver,
                                                   method->ext_method.name);
            if (fn == NULL)
                return sem_fail(s, SEM_ERR_INTERNAL, method->pos,
                                "%s is missing from the table",
                                method->ext_method.name);
            if (!visit(s, fn, ctx))
                return false;
        }
    }
    return true;
}

/**
 * @brief CalleeVisit that counts the functions.
 *
 * @param ctx size_t counter to increment
 * @return always true
 */
static bool count_visit(Sem* s, SymFunc* fn, void* ctx)
{
    (void)s;
    (void)fn;
    (*(size_t*)ctx)++;
    return true;
}

/**
 * @brief CalleeVisit that starts Tarjan's search in fn.
 *
 * Only in a function not reached from an earlier one, the call graph does
 * not have to be connected.
 *
 * @param ctx the Tarjan state
 * @return false on an error
 */
static bool scc_root(Sem* s, SymFunc* fn, void* ctx)
{
    if (fn->scc_index != 0)
        return true;
    return scc_connect(s, fn, ctx);
}

/**
 * @brief Checks that every function in a call cycle has a return type.
 *
 * Runs between the passes: it needs every signature, and it has to come
 * before the inference, which would otherwise type a function of a cycle
 * from an annotated one (Spec 2.3, p.6, #170).
 *
 * @param s       state of the analysis, after the first pass
 * @param program N_PROGRAM
 * @return false on an error, error 6 for a cycle with a function without a
 *         return type
 */
static bool check_call_cycles(Sem* s, Node* program)
{
    size_t count = 0;
    if (!for_each_function(s, program, count_visit, &count))
        return false;
    if (count == 0)
        return true;

    /* every function is pushed once at most, so the stack never grows */
    Tarjan t = {.caller = NULL, .next_index = 1, .top = 0};
    t.stack = malloc(count * sizeof *t.stack);
    if (t.stack == NULL)
        return sem_fail(s, SEM_ERR_INTERNAL, program->pos, "out of memory");

    bool ok = for_each_function(s, program, scc_root, &t);
    free(t.stack);
    return ok;
}

/*
Both the parameters and the receiver are non-modifiable local variables of
the body (Spec 2.3 p.6, 5.9 p.16) and they belong in the SAME scope as that
body: a val of the same name in the body is then a redefinition, i.e. 4
(#44).
*/
static bool bind_params(Sem* s, SymFunc* fn)
{
    if (fn->recv != NULL)
    {
        SymVar recv = {
            .name = fn->recv->param.name,
            .type = fn->recv->param.type,
            .is_var = false
        };
        if (!define_var(s, recv, fn->recv->pos))
            return false;
    }
    if (fn->param_lists == NULL)
        return true;
    for (const Node* list = fn->param_lists->head; list != NULL;
         list = list->next)
    {
        for (const Node* param = list->param_list.params.head; param != NULL;
             param = param->next)
        {
            SymVar var = {
                .name = param->param.name,
                .type = param->param.type,
                .is_var = false
            };
            if (!define_var(s, var, param->pos))
                return false;
        }
    }
    return true;
}

/* Checks the body and settles the return type: the result of the body is
 * either compared against it or it is inferred from it (Spec 2.3, p.6, rules
 * 2 to 4) */
static bool check_fn_body(Sem* s, SymFunc* fn)
{
    bool returns = false;
    Node** body = fn_body(fn);
    Type result = sem_check_body(s, *body, &returns);
    if (s->err != 0)
        return false;

    if (!fn->has_ret_type)
    {
        /* an annotation is mandatory as soon as the body contains a
         * return, and check_return reported that already - so only a body
         * without a return gets here */
        if (result == TY_UNKNOWN)
            return sem_fail(s, SEM_ERR_TYPE, fn->def->pos,
                            "the result type of %s cannot be inferred",
                            fn->name);
        if (!sem_is_value_type(result))
            return sem_fail(s, SEM_ERR_TYPE, fn->def->pos,
                            "%s cannot return %s", fn->name,
                            sem_type_name(result));
        fn->ret_type = result;
        *fn_ret_type(fn) = result;
        /* an inferred Double may still come from an Int branch of an if */
        if (result == TY_DOUBLE && !sem_coerce_body_result(s, body, result))
            return false;
    }
    else if (fn->ret_type != TY_UNIT && !returns)
    {
        /* in a function with an explicit Unit the returned value is
         * evaluated and thrown away (rule 4), so this check is for the
         * others only */
        if (result == TY_UNKNOWN)
            return sem_fail(s, SEM_ERR_TYPE, fn->def->pos,
                            "the body of %s has no usable result", fn->name);
        if (!sem_assignable(fn->ret_type, result))
            return sem_fail(s, SEM_ERR_TYPE, fn->def->pos,
                            "the body of %s results in %s, expected %s",
                            fn->name, sem_type_name(result),
                            sem_type_name(fn->ret_type));
        if (!sem_coerce_body_result(s, body, fn->ret_type))
            return false;
    }

    if (fn->is_main && fn->ret_type != TY_UNIT)
        return sem_fail(s, SEM_ERR_TYPE, fn->def->pos,
                        "a function marked @main must return Unit");
    return true;
}

bool sem_check_function(Sem* s, SymFunc* fn)
{
    if (s->err != 0)
        return false;
    if (fn->checked)
        return true;
    if (fn->resolving)
        /* a return type annotation is mandatory for direct and indirect
         * recursion alike (Spec 2.3, p.6), so a cycle in the inference is
         * error 6 */
        return sem_fail(s, SEM_ERR_TYPE, fn->def->pos,
                        "%s needs a return type annotation, it is part of a "
                        "call cycle",
                        fn->name);
    fn->resolving = true;

    if (!walk_callees(s, *fn_body(fn), resolve_visit, NULL))
        return false;

    if (!scope_stack_push(s->scopes))
        return sem_fail(s, SEM_ERR_INTERNAL, fn->def->pos, "out of memory");
    SymFunc* outer = s->fn;
    s->fn = fn;
    bool ok = bind_params(s, fn) && check_fn_body(s, fn);
    s->fn = outer;
    scope_stack_pop(s->scopes);
    if (!ok)
        return false;

    fn->resolving = false;
    fn->checked = true;
    return true;
}

Type sem_ret_type(Sem* s, SymFunc* fn, Pos pos)
{
    if (fn->ret_type != TY_UNKNOWN)
        return fn->ret_type;
    /* The return types of the called functions are filled in before the
     * body is checked (resolve_visit), so an unknown type here means a
     * call cycle with no annotation - it never means "try again" (#42). */
    sem_fail(s, SEM_ERR_TYPE, pos,
             "%s needs a return type annotation, it is part of a call cycle",
             fn->name);
    return TY_UNKNOWN;
}

/**
 * @brief CalleeVisit that checks the body of fn (second pass).
 *
 * @param ctx unused
 * @return false on an error in the body
 */
static bool check_visit(Sem* s, SymFunc* fn, void* ctx)
{
    (void)ctx;
    return sem_check_function(s, fn);
}

/**
 * @brief The second pass: checks the body of every function and method.
 *
 * @param s       state of the analysis, after check_call_cycles
 * @param program N_PROGRAM
 * @return false on the first error
 */
static bool check_bodies(Sem* s, Node* program)
{
    return for_each_function(s, program, check_visit, NULL);
}

int semantic_analyze(Node* program, ScopeStack* scopes)
{
    if (program == NULL || program->kind != N_PROGRAM || scopes == NULL)
    {
        fprintf(stderr, "internal error: semantic analysis got no program\n");
        return SEM_ERR_INTERNAL;
    }

    Sem s = {.scopes = scopes, .funcs = func_table_new(), .fn = NULL, .err = 0};
    if (s.funcs == NULL)
    {
        fprintf(stderr, "internal error: out of memory\n");
        return SEM_ERR_INTERNAL;
    }

    if (collect_signatures(&s, program) && check_call_cycles(&s, program))
        check_bodies(&s, program);

    /* the analysis owns the function table, main.c owns the scopes
     * (#40) */
    func_table_free(s.funcs);
    return s.err;
}
