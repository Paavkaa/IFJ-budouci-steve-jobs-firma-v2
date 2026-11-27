/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xpysden00 - Denis Pys
*/

/*
Code generator: walks the AST and writes IFJcode26 (Spec 7, p.18).

Layout of the generated program:
    .IFJcode26
    DEFVAR GF@%tmp     scratch for discarded values
    DEFVAR GF@%lhs     operands parked while an operator needs them twice
    DEFVAR GF@%rhs
    CREATEFRAME
    CALL $<main>       the @main function, whatever its name
    EXIT int@0         functions below are entered only through CALL
    LABEL $<function>  one block per function definition
    PUSHFRAME
    DEFVAR ...         every local of the function, see below
    ...
    POPFRAME
    RETURN

Naming: IFJ26 identifiers cannot contain '$' or '%' (Spec 1.1, p.2), so a
function label is "$" + its name and names invented by the generator use '%'.
Neither can collide with a user name.

Frames and locals (#53): the caller runs CREATEFRAME and CALL, the callee
turns TF into its own LF with PUSHFRAME and gives it back with POPFRAME
before RETURN. Every activation therefore has its own LF and recursion
cannot mix up locals. All locals of a function are declared right after
PUSHFRAME: a second DEFVAR of the same variable is error 52, so a DEFVAR
must never sit inside a loop. A local is named "<name>$<n>", n counting the
variable definitions of the function in source order, so a shadowing
definition in a nested block (Spec 2.2, p.5) gets its own variable.

Calling convention (#54):
  - Arguments: the n-th parameter, counted across all parameter lists
    (PARAMLISTS), travels in TF@%p<n>; the callee reads it as LF@%p<n> and
    never copies it, parameters are immutable (Spec 2.3, p.6). When every
    argument is a term the caller moves it straight into TF. Otherwise all
    arguments are first evaluated left to right onto the data stack and only
    then popped into a fresh TF, because evaluating an argument may itself
    call a function (FUNEXP), which would replace a TF prepared too early.
  - Return value: a function whose return type is not Unit leaves exactly
    one value on the data stack. A Unit function leaves nothing (its result
    is evaluated and discarded, Spec 2.3 rule 4); where a caller needs the
    value () it pushes nil@nil itself, and the literal () is the operand
    nil@nil as well. A caller that ignores a non-Unit
    result pops it into GF@%tmp.
  - func_def.ret_type is taken as the final return type, so semantic
    analysis has to fill it in for a function without an annotation.

Expressions are evaluated onto the data stack; a term (literal or variable)
is written directly as an operand where an instruction accepts one. Both
operands of a binary operator are evaluated left to right (Spec 3, p.8) and
the stack form of the instruction combines them. Operands of one operator
always have the same type: where IFJ26 widens Int to Double, semantic
analysis inserts an N_CAST node, which becomes INT2FLOATS. The generator
never infers a type itself (#57): an arithmetic operator picks its
instruction by the type semantic analysis stored in its node (Node.type),
e.g. DIVS for Double and IDIV for Int, and a node still TY_UNKNOWN is an
internal error. Int division needs a correction after IDIV (#58), see
gen_int_div, and + on String is CONCAT (#60).

Control flow (#55): every if gets a number n unique in the whole program
(labels share one namespace, Spec 7.4.8, p.24) and the labels %if<n>_else
and %if<n>_end. The condition is evaluated once, a false result jumps past
the then-branch:
    <condition>
    PUSHS bool@false
    JUMPIFEQS %if<n>_else      (%if<n>_end without else)
    <then>
    JUMP %if<n>_end
    LABEL %if<n>_else
    <else>
    LABEL %if<n>_end

A while loop (#56) takes a number from the same counter. Its condition is
tested before every iteration, the first one included, so a loop that never
runs only evaluates the condition once:
    LABEL %while<n>_cond
    <condition>
    PUSHS bool@false
    JUMPIFEQS %while<n>_end
    <body>
    JUMP %while<n>_cond
    LABEL %while<n>_end
The body declares nothing itself: its locals were declared after PUSHFRAME.

An if used as an expression (#174, CONTROL) has the layout of the if
statement, but each branch leaves its value on the data stack; a block
branch runs its statements and its last one gives the value. A body ending
with an if with else gives its value the same way (Spec 2.3 rule 3). The
locals of block branches are declared after PUSHFRAME like all others.

A for loop (#173, CONTROL) keeps its control variable as an ordinary local
"<name>$<n>" and its bound and step, evaluated once, in the hidden locals
"%to$<n>" and "%step$<n>"; all three are declared after PUSHFRAME. The
layout is described at gen_for.

Built-in functions (#62, #64, #65) are generated inline at the call site,
there is no function to CALL. The arguments go to a fresh TF exactly as for
a user function (TF@%p<n>), and the code of the built-in uses that TF as its
scratch frame: it declares what it needs there, DEFVAR included, which is
safe even inside a loop because every call creates a new TF. The result
ends in TF@%r and is pushed only when the caller uses it. TF stays free
until the next call creates its own, so nothing can overwrite it meanwhile.
A built-in that needs labels takes a number from the same counter as if and
while. print (#61) and toStr (#63) take Any and choose their code by the
type semantic analysis resolved for the argument.

The value members toString, toInt, floor and length (#177, VALMEM) are
generated the same way, with the receiver as the argument. An extension
method (#175, #176, EXTKW) is a function labelled "$<Type>%<name>" whose
receiver is its first parameter, %p1; its own parameters follow.
*/

#include "codegen.h"
#include "parser.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* A visible variable: a local "<name>$<id>" or the parameter "%p<id>" */
typedef struct
{
    const char* name;
    unsigned id;
    bool is_param;
} Binding;

typedef struct
{
    FILE* out;
    const Node* program;
    /* Visible variables, innermost last; a block truncates it back on exit */
    Binding* bindings;
    size_t binding_count;
    size_t binding_cap;
    /* Variable definitions of the current function seen so far */
    unsigned var_count;
    /* The current function returns Unit, so its results are discarded */
    bool returns_unit;
    /* Control structures generated so far, numbers their labels */
    unsigned label_count;
} Gen;

/* Writes one formatted instruction line. Write errors are checked once at the
 * end through ferror. */
/*
 * AI refactored and tested
 */
static void emit(Gen* g, const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vfprintf(g->out, fmt, args);
    va_end(args);
    fputc('\n', g->out);
}

/* Reports a node the generator cannot translate and returns false so the
 * caller can propagate the failure. */
/*
 * AI refactored and tested
 */
static bool unsupported(const Node* node)
{
    fprintf(stderr, "codegen: unsupported construct (node kind %d) at %d:%d\n",
            (int)node->kind, node->pos.line, node->pos.col);
    return false;
}

/* Makes name visible as the variable described by b. False if allocation
 * fails. */
/*
 * AI refactored and tested
 */
static bool bind(Gen* g, Binding b)
{
    if (g->binding_count == g->binding_cap)
    {
        size_t cap = g->binding_cap == 0 ? 16 : g->binding_cap * 2;
        Binding* grown = realloc(g->bindings, cap * sizeof(Binding));
        if (grown == NULL)
        {
            fprintf(stderr, "codegen: out of memory\n");
            return false;
        }
        g->bindings = grown;
        g->binding_cap = cap;
    }
    g->bindings[g->binding_count++] = b;
    return true;
}

/* Returns the innermost visible variable called name, NULL (with a message)
 * if there is none - semantic analysis rejects that program (error 3). The
 * pointer is valid only until the next bind. */
/*
 * AI refactored and tested
 */
static const Binding* resolve(const Gen* g, const char* name)
{
    for (size_t i = g->binding_count; i > 0; i--)
    {
        if (strcmp(g->bindings[i - 1].name, name) == 0)
        {
            return &g->bindings[i - 1];
        }
    }
    fprintf(stderr, "codegen: undefined variable '%s'\n", name);
    return NULL;
}

/* Writes the operand of a variable, e.g. "LF@count$2" or "LF@%p1". */
/*
 * AI refactored and tested
 */
static void put_var(Gen* g, const Binding* b)
{
    if (b->is_param)
    {
        fprintf(g->out, "LF@%%p%u", b->id);
    }
    else
    {
        fprintf(g->out, "LF@%s$%u", b->name, b->id);
    }
}

/* Writes a string constant. Characters 0-32, '#', '\' and everything
 * outside printable ASCII go out as a three-digit \xyz escape (Spec 7.3,
 * p.20); the value itself is never quoted. */
/*
 * AI refactored and tested
 */
static void put_string(Gen* g, const char* value)
{
    fputs("string@", g->out);
    for (const unsigned char* c = (const unsigned char*)value; *c != '\0'; c++)
    {
        if (*c <= 32 || *c == '#' || *c == '\\' || *c >= 127)
        {
            fprintf(g->out, "\\%03u", (unsigned)*c);
        }
        else
        {
            fputc(*c, g->out);
        }
    }
}

/* True for a statement node; any other node in statement position is an
 * expression whose value is the statement's value. */
/*
 * AI refactored and tested
 */
static bool is_statement(const Node* node)
{
    switch (node->kind)
    {
    case N_VAR_DEF:
    case N_ASSIGN:
    case N_EXPR_STMT:
    case N_RETURN_STMT:
    case N_IF_STMT:
    case N_WHILE_STMT:
    case N_FOR_STMT:
    case N_BLOCK:
        return true;
    default:
        return false;
    }
}

/* True for a literal or a variable, which can be written as an operand. */
/*
 * AI refactored and tested
 */
static bool is_term(const Node* expr)
{
    switch (expr->kind)
    {
    case N_INT_LIT:
    case N_DOUBLE_LIT:
    case N_STRING_LIT:
    case N_BOOL_LIT:
    case N_IDENT:
        return true;
    default:
        return false;
    }
}

/* Writes a term as an operand: float in printf's %a form (Spec 7.3, p.20),
 * a variable as its LF name. False if a variable is not visible. */
/*
 * AI refactored and tested
 */
static bool put_term(Gen* g, const Node* term)
{
    switch (term->kind)
    {
    case N_INT_LIT:
        fprintf(g->out, "int@%" PRId64, term->int_lit.value);
        return true;
    case N_DOUBLE_LIT:
        fprintf(g->out, "float@%a", term->double_lit.value);
        return true;
    case N_STRING_LIT:
        put_string(g, term->string_lit.value);
        return true;
    case N_BOOL_LIT:
        fputs(term->bool_lit.value ? "bool@true" : "bool@false", g->out);
        return true;
    case N_IDENT:
    {
        /* The parser builds the literal () as an N_IDENT, see parser.h */
        if (strcmp(term->ident.name, UNIT_LITERAL_NAME) == 0)
        {
            fputs("nil@nil", g->out);
            return true;
        }
        const Binding* b = resolve(g, term->ident.name);
        if (b == NULL)
        {
            return false;
        }
        put_var(g, b);
        return true;
    }
    default:
        return unsupported(term);
    }
}

/* Returns the user function called name, NULL if there is none (a built-in
 * function or a program semantic analysis would reject). */
/*
 * AI refactored and tested
 */
static const Node* find_function(const Gen* g, const char* name)
{
    for (const Node* item = g->program->program.items.head; item != NULL;
         item = item->next)
    {
        if (item->kind == N_FUNC_DEF && strcmp(item->func_def.name, name) == 0)
        {
            return item;
        }
    }
    return NULL;
}

/* Returns the number of nodes in every inner list of lists together:
 * arguments of N_ARG_LISTs or parameters of N_PARAM_LISTs. */
/*
 * AI refactored and tested
 */
static unsigned count_nested(const List* lists, bool params)
{
    unsigned count = 0;
    for (const Node* list = lists->head; list != NULL; list = list->next)
    {
        const Node* item =
            params ? list->param_list.params.head : list->arg_list.args.head;
        for (; item != NULL; item = item->next)
        {
            count++;
        }
    }
    return count;
}

/*
 * AI refactored and tested
 */
static bool gen_expr(Gen* g, const Node* expr);

/* Declares TF@%p<n> and moves the term arg into it. False if a variable is
 * not visible. */
/*
 * AI refactored and tested
 */
static bool move_arg(Gen* g, unsigned n, const Node* arg)
{
    emit(g, "DEFVAR TF@%%p%u", n);
    fprintf(g->out, "MOVE TF@%%p%u ", n);
    bool ok = put_term(g, arg);
    fputc('\n', g->out);
    return ok;
}

/* Fills a fresh TF with the arguments of a call, see the calling convention
 * at the top of the file. first, unless NULL, goes before the arguments as
 * TF@%p1: the receiver of an extension method. count includes it. False on
 * failure. */
/*
 * AI refactored and tested
 */
static bool gen_args(Gen* g, const Node* first, const List* arg_lists,
                     unsigned count)
{
    bool all_terms = first == NULL || is_term(first);
    for (const Node* list = arg_lists->head; list != NULL; list = list->next)
    {
        for (const Node* arg = list->arg_list.args.head; arg != NULL;
             arg = arg->next)
        {
            all_terms = all_terms && is_term(arg);
        }
    }

    if (all_terms)
    {
        emit(g, "CREATEFRAME");
        unsigned n = 0;
        if (first != NULL && !move_arg(g, ++n, first))
        {
            return false;
        }
        for (const Node* list = arg_lists->head; list != NULL;
             list = list->next)
        {
            for (const Node* arg = list->arg_list.args.head; arg != NULL;
                 arg = arg->next)
            {
                if (!move_arg(g, ++n, arg))
                {
                    return false;
                }
            }
        }
        return true;
    }

    if (first != NULL && !gen_expr(g, first))
    {
        return false;
    }
    for (const Node* list = arg_lists->head; list != NULL; list = list->next)
    {
        for (const Node* arg = list->arg_list.args.head; arg != NULL;
             arg = arg->next)
        {
            if (!gen_expr(g, arg))
            {
                return false;
            }
        }
    }
    emit(g, "CREATEFRAME");
    for (unsigned n = 1; n <= count; n++)
    {
        emit(g, "DEFVAR TF@%%p%u", n);
    }
    for (unsigned n = count; n > 0; n--)
    {
        emit(g, "POPS TF@%%p%u", n);
    }
    return true;
}

/* Reads one value of type into TF@%r. READ marks input it cannot use with
 * nil (that is how readIntMaybe tells it apart), the built-in returns
 * fallback instead (Spec 4, p.8). */
/*
 * AI refactored and tested
 */
static void gen_read(Gen* g, const char* type, const char* fallback)
{
    unsigned n = ++g->label_count;
    emit(g, "READ TF@%%r %s", type);
    emit(g, "JUMPIFNEQ %%read%u_end TF@%%r nil@nil", n);
    emit(g, "MOVE TF@%%r %s", fallback);
    emit(g, "LABEL %%read%u_end", n);
}

/*
 * AI refactored and tested
 */
static void builtin_read_line(Gen* g)
{
    gen_read(g, "string", "string@");
}

/*
 * AI refactored and tested
 */
static void builtin_read_int(Gen* g)
{
    gen_read(g, "int", "int@0");
}

/*
 * AI refactored and tested
 */
static void builtin_read_double(Gen* g)
{
    gen_read(g, "float", "float@0x0p+0");
}

/* readBoolean() (BOOLTHEN, Spec 5.2, p.10): READ gives nil for everything
 * but exactly "true" and "false", EOF included, and that reads as false. */
/*
 * AI refactored and tested
 */
static void builtin_read_boolean(Gen* g)
{
    gen_read(g, "bool", "bool@false");
}

/*
 * AI refactored and tested
 */
static void builtin_str_length(Gen* g)
{
    emit(g, "STRLEN TF@%%r TF@%%p1");
}

/* Range check of a built-in: evaluates "<op> a b" into TF@%bad and jumps to
 * <prefix><n>_err when the result equals expected. */
/*
 * AI refactored and tested
 */
static void jump_if(Gen* g, const char* prefix, unsigned n, const char* op,
                    const char* a, const char* b, bool expected)
{
    emit(g, "%s TF@%%bad %s %s", op, a, b);
    emit(g, "JUMPIFEQ %s%u_err TF@%%bad bool@%s", prefix, n,
         expected ? "true" : "false");
}

/* subStr(value, start, end) (Spec 4, p.9). Each of the five range errors
 * ends the program with code 40 (Spec 6, p.18); otherwise the characters
 * start..end-1 are appended one by one, there is no substring instruction.
 * start == end gives the empty string. The parameter TF@%p2 is the loop
 * index, nobody reads it afterwards. */
/*
 * AI refactored and tested
 */
static void builtin_sub_str(Gen* g)
{
    unsigned n = ++g->label_count;
    emit(g, "DEFVAR TF@%%len");
    emit(g, "STRLEN TF@%%len TF@%%p1");
    emit(g, "DEFVAR TF@%%bad");
    jump_if(g, "%substr", n, "LT", "TF@%p2", "int@0", true);
    jump_if(g, "%substr", n, "LT", "TF@%p3", "int@0", true);
    jump_if(g, "%substr", n, "GT", "TF@%p2", "TF@%p3", true);
    jump_if(g, "%substr", n, "LT", "TF@%p2", "TF@%len", false);
    jump_if(g, "%substr", n, "GT", "TF@%p3", "TF@%len", true);

    emit(g, "MOVE TF@%%r string@");
    emit(g, "DEFVAR TF@%%c");
    emit(g, "LABEL %%substr%u_loop", n);
    emit(g, "JUMPIFEQ %%substr%u_end TF@%%p2 TF@%%p3", n);
    emit(g, "GETCHAR TF@%%c TF@%%p1 TF@%%p2");
    emit(g, "CONCAT TF@%%r TF@%%r TF@%%c");
    emit(g, "ADD TF@%%p2 TF@%%p2 int@1");
    emit(g, "JUMP %%substr%u_loop", n);
    emit(g, "LABEL %%substr%u_err", n);
    emit(g, "EXIT int@40");
    emit(g, "LABEL %%substr%u_end", n);
}

/* ord(value, index) (Spec 4, p.9): -1 for an index outside the string, which
 * covers the empty string too. The bounds are checked before STRI2INT, which
 * would end the program with error 58; a bad index jumps over it and the
 * preset -1 stays. */
/*
 * AI refactored and tested
 */
static void builtin_ord(Gen* g)
{
    unsigned n = ++g->label_count;
    emit(g, "MOVE TF@%%r int@-1");
    emit(g, "DEFVAR TF@%%len");
    emit(g, "STRLEN TF@%%len TF@%%p1");
    emit(g, "DEFVAR TF@%%bad");
    jump_if(g, "%ord", n, "LT", "TF@%p2", "int@0", true);
    jump_if(g, "%ord", n, "LT", "TF@%p2", "TF@%len", false);
    emit(g, "STRI2INT TF@%%r TF@%%p1 TF@%%p2");
    emit(g, "LABEL %%ord%u_err", n);
}

/* chr(code) (Spec 4, p.9): a code outside 0..127 is a runtime error, and the
 * error 58 of INT2CHAR is exactly that. */
/*
 * AI refactored and tested
 */
static void builtin_chr(Gen* g)
{
    emit(g, "INT2CHAR TF@%%r TF@%%p1");
}

/* print(value) (Spec 4, p.8): WRITE prints Int, Double (as %a, unlike
 * toStr), String and Boolean the way IFJ26 wants, and the value () of Unit,
 * nil in the target code, is printed as "()". The argument has been
 * evaluated anyway, so its side effects happen. print itself returns (). */
/*
 * AI refactored and tested
 */
static void builtin_print(Gen* g, Type arg)
{
    emit(g, "WRITE %s", arg == TY_UNIT ? "string@()" : "TF@%p1");
    emit(g, "MOVE TF@%%r nil@nil");
}

/* toStr(value) (Spec 4, p.9): the text print would write, except that a
 * Double goes through FLOAT2STR (%.2f for a nonzero fraction) instead of the
 * %a of WRITE. Boolean has no conversion instruction, so "true" or "false"
 * is chosen by a jump (Spec 5.2, p.10); () of Unit is "()". */
/*
 * AI refactored and tested
 */
static void builtin_to_str(Gen* g, Type arg)
{
    switch (arg)
    {
    case TY_INT:
        emit(g, "INT2STR TF@%%r TF@%%p1");
        break;
    case TY_DOUBLE:
        emit(g, "FLOAT2STR TF@%%r TF@%%p1");
        break;
    case TY_BOOL:
    {
        unsigned n = ++g->label_count;
        emit(g, "MOVE TF@%%r string@false");
        emit(g, "JUMPIFEQ %%tostr%u_end TF@%%p1 bool@false", n);
        emit(g, "MOVE TF@%%r string@true");
        emit(g, "LABEL %%tostr%u_end", n);
        break;
    }
    case TY_UNIT:
        emit(g, "MOVE TF@%%r string@()");
        break;
    default:
        /* TY_STRING is already its own representation */
        emit(g, "MOVE TF@%%r TF@%%p1");
        break;
    }
}

/* toInt(value) (Spec 4, p.9): FLOAT2INT cuts off the fraction exactly as
 * required. */
/*
 * AI refactored and tested
 */
static void builtin_to_int(Gen* g)
{
    emit(g, "FLOAT2INT TF@%%r TF@%%p1");
}

/* A built-in function: its code computes TF@%r from TF@%p1..TF@%p<params>.
 * A built-in taking Any has a typed_body instead of body, which gets the
 * type semantic analysis resolved for its single argument. */
typedef struct
{
    const char* name;
    unsigned params;
    void (*body)(Gen* g);
    void (*typed_body)(Gen* g, Type arg);
} Builtin;

/*
 * AI refactored and tested
 */
static const Builtin builtins[] = {
    {"print", 1, NULL, builtin_print},
    {"readLine", 0, builtin_read_line, NULL},
    {"readInt", 0, builtin_read_int, NULL},
    {"readDouble", 0, builtin_read_double, NULL},
    {"readBoolean", 0, builtin_read_boolean, NULL},
    {"strLength", 1, builtin_str_length, NULL},
    {"subStr", 3, builtin_sub_str, NULL},
    {"ord", 2, builtin_ord, NULL},
    {"chr", 1, builtin_chr, NULL},
    {"toStr", 1, NULL, builtin_to_str},
    {"toInt", 1, builtin_to_int, NULL},
};

/* Returns the first argument of a call across all its argument lists, NULL
 * for a call without arguments. */
/*
 * AI refactored and tested
 */
static const Node* first_arg(const List* arg_lists)
{
    for (const Node* list = arg_lists->head; list != NULL; list = list->next)
    {
        if (list->arg_list.args.head != NULL)
        {
            return list->arg_list.args.head;
        }
    }
    return NULL;
}

/* Generates a call of a built-in function inline, see the top of the file.
 * With want_value the result is left on the data stack. False for an unknown
 * name or a wrong argument count (semantic analysis rejects both), or an
 * argument of a typed built-in without a resolved type. */
/*
 * AI refactored and tested
 */
static bool gen_builtin(Gen* g, const Node* call, const char* name,
                        const List* arg_lists, bool want_value)
{
    const Builtin* builtin = NULL;
    for (size_t i = 0; i < sizeof builtins / sizeof builtins[0]; i++)
    {
        if (strcmp(builtins[i].name, name) == 0)
        {
            builtin = &builtins[i];
        }
    }
    if (builtin == NULL)
    {
        return unsupported(call);
    }
    unsigned count = count_nested(arg_lists, false);
    if (count != builtin->params)
    {
        fprintf(stderr, "codegen: wrong argument count for '%s' at %d:%d\n",
                name, call->pos.line, call->pos.col);
        return false;
    }
    const Node* arg = builtin->typed_body != NULL ? first_arg(arg_lists) : NULL;
    if (arg != NULL && arg->type == TY_UNKNOWN)
    {
        return unsupported(arg);
    }
    if (!gen_args(g, NULL, arg_lists, count))
    {
        return false;
    }
    emit(g, "DEFVAR TF@%%r");
    if (builtin->typed_body != NULL)
    {
        builtin->typed_body(g, arg->type);
    }
    else
    {
        builtin->body(g);
    }
    if (want_value)
    {
        emit(g, "PUSHS TF@%%r");
    }
    return true;
}

/* Handles the result of a call just made: a Unit callee leaves nothing, so a
 * caller that wants the value () pushes nil@nil itself; a caller that
 * ignores the value of any other callee pops it into GF@%tmp. */
/*
 * AI refactored and tested
 */
static void call_result(Gen* g, Type ret_type, bool want_value)
{
    bool callee_unit = ret_type == TY_UNIT;
    if (want_value && callee_unit)
    {
        emit(g, "PUSHS nil@nil");
    }
    else if (!want_value && !callee_unit)
    {
        emit(g, "POPS GF@%%tmp");
    }
}

/* Generates a call of a user function. With want_value the call leaves its
 * value on the data stack (nil@nil for a Unit function), otherwise it leaves
 * nothing. A name that is not a user function is a built-in one. False on
 * failure. */
/*
 * AI refactored and tested
 */
static bool gen_call(Gen* g, const Node* call, const char* name,
                     const List* arg_lists, bool want_value)
{
    const Node* callee = find_function(g, name);
    if (callee == NULL)
    {
        return gen_builtin(g, call, name, arg_lists, want_value);
    }
    unsigned count = count_nested(arg_lists, false);
    if (count != count_nested(&callee->func_def.param_lists, true))
    {
        fprintf(stderr, "codegen: wrong argument count for '%s' at %d:%d\n",
                name, call->pos.line, call->pos.col);
        return false;
    }
    if (!gen_args(g, NULL, arg_lists, count))
    {
        return false;
    }
    emit(g, "CALL $%s", name);
    call_result(g, callee->func_def.ret_type, want_value);
    return true;
}

/* The name of type in IFJ26, part of the label of an extension method */
/*
 * AI refactored and tested
 */
static const char* type_name(Type type)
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
        return "Unknown";
    }
}

/* Returns the extension method name of the type receiver, NULL if there is
 * none (a program semantic analysis would reject). */
/*
 * AI refactored and tested
 */
static const Node* find_method(const Gen* g, Type receiver, const char* name)
{
    for (const Node* item = g->program->program.items.head; item != NULL;
         item = item->next)
    {
        if (item->kind != N_EXT_BLOCK)
        {
            continue;
        }
        const Node* param = item->ext_block.receiver;
        if (param == NULL || param->param.type != receiver)
        {
            continue;
        }
        for (const Node* method = item->ext_block.methods.head; method != NULL;
             method = method->next)
        {
            if (strcmp(method->ext_method.name, name) == 0)
            {
                return method;
            }
        }
    }
    return NULL;
}

/* Generates receiver.name(...) of an extension method (EXTKW, Spec 5.9,
 * p.16): a call whose first argument TF@%p1 is the receiver, evaluated
 * before the other arguments, of the function $<Type>%<name> - '%' keeps the
 * label apart from user functions, the type from methods of other types.
 * Results as in gen_call. False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_method_call(Gen* g, const Node* expr, bool want_value)
{
    const Node* receiver = expr->member.receiver;
    const Node* method = find_method(g, receiver->type, expr->member.name);
    if (method == NULL)
    {
        return unsupported(expr);
    }
    unsigned count = count_nested(&expr->member.arg_lists, false);
    if (count != count_nested(&method->ext_method.param_lists, true))
    {
        fprintf(stderr, "codegen: wrong argument count for '%s' at %d:%d\n",
                expr->member.name, expr->pos.line, expr->pos.col);
        return false;
    }
    if (!gen_args(g, receiver, &expr->member.arg_lists, count + 1))
    {
        return false;
    }
    emit(g, "CALL $%s%%%s", type_name(receiver->type), method->ext_method.name);
    call_result(g, method->ext_method.ret_type, want_value);
    return true;
}

/* floor of a Double (VALMEM, Spec 5.4, p.12): there is no instruction for it,
 * so FLOAT2INT cuts the fraction off and a result that ended up above the
 * value - a negative number with a fraction - goes one lower. A value with no
 * fraction is its own floor, which keeps -0.0. From 2^52 up in magnitude a
 * Double has no fraction at all, and FLOAT2INT would overflow int64 there, so
 * such a value is returned before the conversion. */
/*
 * AI refactored and tested
 */
static void member_floor(Gen* g)
{
    unsigned n = ++g->label_count;
    emit(g, "DEFVAR TF@%%i");
    emit(g, "DEFVAR TF@%%cut");
    emit(g, "DEFVAR TF@%%bad");
    emit(g, "MOVE TF@%%r TF@%%p1");
    emit(g, "LT TF@%%bad TF@%%p1 float@0x1p+52");
    emit(g, "JUMPIFEQ %%floor%u_end TF@%%bad bool@false", n);
    emit(g, "GT TF@%%bad TF@%%p1 float@-0x1p+52");
    emit(g, "JUMPIFEQ %%floor%u_end TF@%%bad bool@false", n);
    emit(g, "FLOAT2INT TF@%%i TF@%%p1");
    emit(g, "INT2FLOAT TF@%%cut TF@%%i");
    emit(g, "JUMPIFEQ %%floor%u_end TF@%%cut TF@%%p1", n);
    emit(g, "MOVE TF@%%r TF@%%cut");
    emit(g, "GT TF@%%bad TF@%%r TF@%%p1");
    emit(g, "JUMPIFEQ %%floor%u_end TF@%%bad bool@false", n);
    emit(g, "SUB TF@%%r TF@%%r float@0x1p+0");
    emit(g, "LABEL %%floor%u_end", n);
}

/* A member of a value written without parentheses (VALMEM, Spec 5.4, p.12):
 * its code computes TF@%r from the receiver in TF@%p1, like a built-in
 * function. receiver is the type the member applies to, TY_UNKNOWN for any
 * value; toString then gets the receiver type as toStr does. */
typedef struct
{
    Type receiver;
    const char* name;
    void (*body)(Gen* g);
    void (*typed_body)(Gen* g, Type arg);
} Member;

/*
 * AI refactored and tested
 */
static const Member members[] = {
    {TY_UNKNOWN, "toString", NULL, builtin_to_str},
    {TY_DOUBLE, "toInt", builtin_to_int, NULL},
    {TY_DOUBLE, "floor", member_floor, NULL},
    {TY_STRING, "length", builtin_str_length, NULL},
};

/* Returns the value member name of a receiver of type receiver, NULL if
 * there is none. */
/*
 * AI refactored and tested
 */
static const Member* find_member(Type receiver, const char* name)
{
    for (size_t i = 0; i < sizeof members / sizeof members[0]; i++)
    {
        if ((members[i].receiver == TY_UNKNOWN ||
             members[i].receiver == receiver) &&
            strcmp(members[i].name, name) == 0)
        {
            return &members[i];
        }
    }
    return NULL;
}

/* Generates receiver.name (N_MEMBER): a value member, or else a call of an
 * extension method, in the order semantic analysis resolves them (a value
 * member is written without an argument list). The receiver of a value
 * member is evaluated onto the data stack before CREATEFRAME, since it may
 * call a function itself, and then becomes TF@%p1 of a fresh TF the member
 * code works in, exactly as the argument of a built-in function. With
 * want_value the result is left on the data stack. False for a member
 * semantic analysis did not resolve. */
/*
 * AI refactored and tested
 */
static bool gen_member(Gen* g, const Node* expr, bool want_value)
{
    const Node* receiver = expr->member.receiver;
    if (receiver == NULL || receiver->type == TY_UNKNOWN)
    {
        return unsupported(expr);
    }
    const Member* member = NULL;
    if (expr->member.arg_lists.head == NULL)
    {
        member = find_member(receiver->type, expr->member.name);
    }
    if (member == NULL)
    {
        return gen_method_call(g, expr, want_value);
    }
    if (!gen_expr(g, receiver))
    {
        return false;
    }
    emit(g, "CREATEFRAME");
    emit(g, "DEFVAR TF@%%p1");
    emit(g, "POPS TF@%%p1");
    emit(g, "DEFVAR TF@%%r");
    if (member->typed_body != NULL)
    {
        member->typed_body(g, receiver->type);
    }
    else
    {
        member->body(g);
    }
    if (want_value)
    {
        emit(g, "PUSHS TF@%%r");
    }
    return true;
}

/* Applies a non-strict comparison to the two values on the data stack as
 * (strict || equal): LE/GE do not exist (Spec 7.4.3, p.22) and NOT of the
 * opposite comparison would turn true for NaN. The operands are parked in
 * GF@%lhs/GF@%rhs to be pushed twice; nothing in between can call a
 * function, so the globals cannot be overwritten. */
/*
 * AI refactored and tested
 */
static void gen_non_strict(Gen* g, const char* strict)
{
    emit(g, "POPS GF@%%rhs");
    emit(g, "POPS GF@%%lhs");
    emit(g, "PUSHS GF@%%lhs");
    emit(g, "PUSHS GF@%%rhs");
    emit(g, "%s", strict);
    emit(g, "PUSHS GF@%%lhs");
    emit(g, "PUSHS GF@%%rhs");
    emit(g, "EQS");
    emit(g, "ORS");
}

/* True for the types IFJcode26 arithmetic works on */
/*
 * AI refactored and tested
 */
static bool is_numeric(Type type)
{
    return type == TY_INT || type == TY_DOUBLE;
}

/**
 * @brief Divides the two int values on the data stack rounding toward zero.
 *
 * IFJ26 rounds toward zero (Spec 3, p.8). Spec 7.4.3, p.22 says IDIV rounds
 * toward minus infinity, but the reference interpreter ic26int truncates
 * toward zero (#169), so the correction must be right for both. It looks at
 * the remainder r = lhs - quotient * rhs: a quotient truncated toward zero
 * leaves r with the sign of lhs (or zero), a floor quotient that differs from
 * it is one less and leaves r with the opposite sign - only then is 1 added.
 *
 * The operands are parked in GF@%lhs/GF@%rhs and the quotient in GF@%tmp as
 * in gen_non_strict, nothing in between can call a function; rhs is not
 * needed after r is computed, so GF@%rhs holds r. Division by zero stays the
 * interpreter's error 57 (Spec 6, p.18).
 *
 * @param g the generator; the quotient is left on the data stack
 */
/*
 * AI refactored and tested
 */
static void gen_int_div(Gen* g)
{
    unsigned n = ++g->label_count;
    emit(g, "POPS GF@%%rhs");
    emit(g, "POPS GF@%%lhs");
    emit(g, "IDIV GF@%%tmp GF@%%lhs GF@%%rhs");
    /* r = lhs - quotient * rhs */
    emit(g, "PUSHS GF@%%lhs");
    emit(g, "PUSHS GF@%%tmp");
    emit(g, "PUSHS GF@%%rhs");
    emit(g, "MULS");
    emit(g, "SUBS");
    emit(g, "POPS GF@%%rhs");
    /* exact: r == 0 */
    emit(g, "PUSHS GF@%%rhs");
    emit(g, "PUSHS int@0");
    emit(g, "JUMPIFEQS %%idiv%u_end", n);
    /* already toward zero: (r < 0) == (lhs < 0) */
    emit(g, "PUSHS GF@%%rhs");
    emit(g, "PUSHS int@0");
    emit(g, "LTS");
    emit(g, "PUSHS GF@%%lhs");
    emit(g, "PUSHS int@0");
    emit(g, "LTS");
    emit(g, "JUMPIFEQS %%idiv%u_end", n);
    emit(g, "ADD GF@%%tmp GF@%%tmp int@1");
    emit(g, "LABEL %%idiv%u_end", n);
    emit(g, "PUSHS GF@%%tmp");
}

/* Applies an arithmetic operator to the two values on the data stack. The
 * instruction follows the type semantic analysis stored in the node, the
 * operands already have that type (see the top of the file). DIV exists only
 * for float and IDIV only for int (Spec 7.4.3, p.22). False for a type the
 * operator does not take. */
/*
 * AI refactored and tested
 */
static bool gen_arithmetic(Gen* g, const Node* expr)
{
    Type type = expr->type;
    if (!is_numeric(type))
    {
        return unsupported(expr);
    }
    switch (expr->bin_op.op)
    {
    case TOKEN_PLUS:
        emit(g, "ADDS");
        return true;
    case TOKEN_MINUS:
        emit(g, "SUBS");
        return true;
    case TOKEN_MUL:
        emit(g, "MULS");
        return true;
    default:
        if (type == TY_DOUBLE)
        {
            emit(g, "DIVS");
        }
        else
        {
            gen_int_div(g);
        }
        return true;
    }
}

/* Concatenates the two strings on the data stack. CONCAT has no stack form
 * (Spec 7.4.5, p.23), so the operands go through GF@%lhs/GF@%rhs as in
 * gen_non_strict and the result back onto the stack. */
/*
 * AI refactored and tested
 */
static void gen_concat(Gen* g)
{
    emit(g, "POPS GF@%%rhs");
    emit(g, "POPS GF@%%lhs");
    emit(g, "CONCAT GF@%%tmp GF@%%lhs GF@%%rhs");
    emit(g, "PUSHS GF@%%tmp");
}

/* Converts the value on top of the data stack to the text toStr gives
 * (Spec 4, p.9): FLOAT2STRS for Double (%.2f for a nonzero fraction), a
 * jump for Boolean, "()" for the nil of Unit. False for a type without a
 * text. */
/*
 * AI refactored and tested
 */
static bool gen_to_text(Gen* g, Type type)
{
    switch (type)
    {
    case TY_INT:
        emit(g, "INT2STRS");
        return true;
    case TY_DOUBLE:
        emit(g, "FLOAT2STRS");
        return true;
    case TY_STRING:
        return true;
    case TY_UNIT:
        emit(g, "POPS GF@%%tmp");
        emit(g, "PUSHS string@()");
        return true;
    case TY_BOOL:
    {
        unsigned n = ++g->label_count;
        emit(g, "PUSHS bool@true");
        emit(g, "JUMPIFEQS %%text%u_true", n);
        emit(g, "PUSHS string@false");
        emit(g, "JUMP %%text%u_end", n);
        emit(g, "LABEL %%text%u_true", n);
        emit(g, "PUSHS string@true");
        emit(g, "LABEL %%text%u_end", n);
        return true;
    }
    default:
        return false;
    }
}

/* Generates s"..." (INTERPOLATEDS, Spec 5.6, p.13): the parts are evaluated
 * left to right, each one converted the way toStr does it and appended to
 * the text so far, which waits on the data stack - a part that calls a
 * function cannot overwrite it there. No part at all is the empty string.
 * False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_interp(Gen* g, const Node* expr)
{
    const Node* part = expr->interp.parts.head;
    if (part == NULL)
    {
        emit(g, "PUSHS string@");
        return true;
    }
    for (bool first = true; part != NULL; part = part->next, first = false)
    {
        if (!gen_expr(g, part))
        {
            return false;
        }
        if (!gen_to_text(g, part->type))
        {
            return unsupported(part);
        }
        if (!first)
        {
            gen_concat(g);
        }
    }
    return true;
}

/* Generates a unary operator. Minus is multiplication by -1: IFJcode26 has no
 * negation, and unlike 0 - x it keeps the sign of -(0.0). ! of a Boolean is
 * NOTS (BOOLTHEN, Spec 5.2, p.10). False for another operator or a type the
 * operator does not take. */
/*
 * AI refactored and tested
 */
static bool gen_unary(Gen* g, const Node* expr)
{
    token_type_t op = expr->unary_op.op;
    bool typed = (op == TOKEN_MINUS && is_numeric(expr->type)) ||
                 (op == TOKEN_NOT && expr->type == TY_BOOL);
    if (!typed)
    {
        return unsupported(expr);
    }
    if (!gen_expr(g, expr->unary_op.operand))
    {
        return false;
    }
    if (op == TOKEN_NOT)
    {
        emit(g, "NOTS");
        return true;
    }
    emit(g, "PUSHS %s", expr->type == TY_INT ? "int@-1" : "float@-0x1p+0");
    emit(g, "MULS");
    return true;
}

/* Generates && or ||, evaluated short-circuit from left to right (BOOLTHEN,
 * Spec 5.2, p.10): the right operand runs only when the left one does not
 * decide the result. For && (|| swaps false and true):
 *     <lhs>
 *     PUSHS bool@false
 *     JUMPIFEQS %and<n>_short
 *     <rhs>                      its value is the result
 *     JUMP %and<n>_end
 *     LABEL %and<n>_short
 *     PUSHS bool@false
 *     LABEL %and<n>_end
 * Each operator takes a number from the counter of if and while. False on
 * failure or for operands semantic analysis did not resolve to Boolean. */
/*
 * AI refactored and tested
 */
static bool gen_logical(Gen* g, const Node* expr)
{
    const Node* lhs = expr->bin_op.lhs;
    const Node* rhs = expr->bin_op.rhs;
    if (expr->type != TY_BOOL || lhs->type != TY_BOOL || rhs->type != TY_BOOL)
    {
        return unsupported(expr);
    }
    bool is_and = expr->bin_op.op == TOKEN_AND;
    const char* name = is_and ? "and" : "or";
    const char* decides = is_and ? "bool@false" : "bool@true";
    unsigned n = ++g->label_count;

    if (!gen_expr(g, lhs))
    {
        return false;
    }
    emit(g, "PUSHS %s", decides);
    emit(g, "JUMPIFEQS %%%s%u_short", name, n);
    if (!gen_expr(g, rhs))
    {
        return false;
    }
    emit(g, "JUMP %%%s%u_end", name, n);
    emit(g, "LABEL %%%s%u_short", name, n);
    emit(g, "PUSHS %s", decides);
    emit(g, "LABEL %%%s%u_end", name, n);
    return true;
}

/* Generates a binary operator: both operands onto the data stack, then the
 * operation leaves a single value in their place. Relational operators
 * produce bool and work on int, float, string and bool alike (Spec 7.4.3,
 * p.22), so they need no type. && and || skip the right operand when they
 * can, see gen_logical. False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_binary(Gen* g, const Node* expr)
{
    if (expr->bin_op.op == TOKEN_AND || expr->bin_op.op == TOKEN_OR)
    {
        return gen_logical(g, expr);
    }
    if (!gen_expr(g, expr->bin_op.lhs) || !gen_expr(g, expr->bin_op.rhs))
    {
        return false;
    }
    switch (expr->bin_op.op)
    {
    case TOKEN_PLUS:
        if (expr->type == TY_STRING)
        {
            /* Both operands are strings, semantic analysis rejects a mix
             * (error 6) */
            gen_concat(g);
            return true;
        }
        return gen_arithmetic(g, expr);
    case TOKEN_MINUS:
    case TOKEN_MUL:
    case TOKEN_DIV:
        return gen_arithmetic(g, expr);
    case TOKEN_LT:
        emit(g, "LTS");
        return true;
    case TOKEN_GT:
        emit(g, "GTS");
        return true;
    case TOKEN_EQ:
        emit(g, "EQS");
        return true;
    case TOKEN_NEQ:
        emit(g, "EQS");
        emit(g, "NOTS");
        return true;
    case TOKEN_LEQ:
        gen_non_strict(g, "LTS");
        return true;
    case TOKEN_GEQ:
        gen_non_strict(g, "GTS");
        return true;
    default:
        return unsupported(expr);
    }
}

/*
 * AI refactored and tested
 */
static bool gen_if_value(Gen* g, const Node* cond, const Node* then_body,
                         const Node* else_body);

/* Generates an expression and leaves its value on the data stack. False on
 * failure. */
/*
 * AI refactored and tested
 */
static bool gen_expr(Gen* g, const Node* expr)
{
    if (is_term(expr))
    {
        fputs("PUSHS ", g->out);
        bool ok = put_term(g, expr);
        fputc('\n', g->out);
        return ok;
    }
    switch (expr->kind)
    {
    case N_CALL:
        return gen_call(g, expr, expr->call.name, &expr->call.arg_lists, true);
    case N_MEMBER:
        return gen_member(g, expr, true);
    case N_BIN_OP:
        return gen_binary(g, expr);
    case N_UNARY_OP:
        return gen_unary(g, expr);
    case N_CAST:
        /* The only implicit conversion of IFJ26 (Spec 1.3, p.4) */
        if (expr->cast.from != TY_INT || expr->cast.to != TY_DOUBLE)
        {
            return unsupported(expr);
        }
        if (!gen_expr(g, expr->cast.operand))
        {
            return false;
        }
        emit(g, "INT2FLOATS");
        return true;
    case N_INTERP:
        return gen_interp(g, expr);
    case N_IF_EXPR:
        return gen_if_value(g, expr->if_expr.cond, expr->if_expr.then_body,
                            expr->if_expr.else_body);
    default:
        return unsupported(expr);
    }
}

/* Generates an expression whose value is not used: a term has no side
 * effect and produces no code. False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_discard(Gen* g, const Node* expr)
{
    if (is_term(expr))
    {
        return true;
    }
    if (expr->kind == N_CALL)
    {
        return gen_call(g, expr, expr->call.name, &expr->call.arg_lists, false);
    }
    if (expr->kind == N_MEMBER)
    {
        return gen_member(g, expr, false);
    }
    if (!gen_expr(g, expr))
    {
        return false;
    }
    emit(g, "POPS GF@%%tmp");
    return true;
}

/* Generates a value that becomes the result of the current function: left
 * on the data stack, or discarded when the function returns Unit. False on
 * failure. */
/*
 * AI refactored and tested
 */
static bool gen_result(Gen* g, const Node* expr)
{
    return g->returns_unit ? gen_discard(g, expr) : gen_expr(g, expr);
}

/* Stores the value of expr into variable b: a term with one MOVE, anything
 * else through the data stack. False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_store(Gen* g, const Binding* b, const Node* expr)
{
    if (is_term(expr))
    {
        fputs("MOVE ", g->out);
        put_var(g, b);
        fputc(' ', g->out);
        bool ok = put_term(g, expr);
        fputc('\n', g->out);
        return ok;
    }
    if (!gen_expr(g, expr))
    {
        return false;
    }
    fputs("POPS ", g->out);
    put_var(g, b);
    fputc('\n', g->out);
    return true;
}

/* Generates return: the value becomes the result (Spec 2.3 rule 1; a Unit
 * function evaluates and drops it, rule 4), then the frame goes back and
 * control returns. A bare return is allowed only in a Unit function. False
 * on failure. */
/*
 * AI refactored and tested
 */
static bool gen_return(Gen* g, const Node* stmt)
{
    const Node* value = stmt->return_stmt.value;
    if (value == NULL && !g->returns_unit)
    {
        return unsupported(stmt);
    }
    if (value != NULL && !gen_result(g, value))
    {
        return false;
    }
    emit(g, "POPFRAME");
    emit(g, "RETURN");
    return true;
}

/*
 * AI refactored and tested
 */
static bool gen_stmt(Gen* g, const Node* stmt);
/*
 * AI refactored and tested
 */
static bool gen_block(Gen* g, const Node* block);

/* Generates the body of a branch: an indented block, or a single statement
 * or expression (one-line bodies of CONTROL). False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_branch(Gen* g, const Node* body)
{
    return body->kind == N_BLOCK ? gen_block(g, body) : gen_stmt(g, body);
}

/* Generates an if statement, layout at the top of the file. The else branch
 * is optional (BOOLTHEN). Each branch is a scope of its own (Spec 2.4,
 * p.7). False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_if(Gen* g, const Node* stmt)
{
    unsigned n = ++g->label_count;
    const Node* else_body = stmt->if_stmt.else_body;

    if (!gen_expr(g, stmt->if_stmt.cond))
    {
        return false;
    }
    emit(g, "PUSHS bool@false");
    emit(g, "JUMPIFEQS %%if%u_%s", n, else_body != NULL ? "else" : "end");
    if (!gen_branch(g, stmt->if_stmt.then_body))
    {
        return false;
    }
    if (else_body != NULL)
    {
        emit(g, "JUMP %%if%u_end", n);
        emit(g, "LABEL %%if%u_else", n);
        if (!gen_branch(g, else_body))
        {
            return false;
        }
    }
    emit(g, "LABEL %%if%u_end", n);
    return true;
}

/* Generates a while loop, layout at the top of the file. The body is a scope
 * of its own (Spec 2.5, p.7). False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_while(Gen* g, const Node* stmt)
{
    unsigned n = ++g->label_count;
    emit(g, "LABEL %%while%u_cond", n);
    if (!gen_expr(g, stmt->while_stmt.cond))
    {
        return false;
    }
    emit(g, "PUSHS bool@false");
    emit(g, "JUMPIFEQS %%while%u_end", n);
    if (!gen_branch(g, stmt->while_stmt.body))
    {
        return false;
    }
    emit(g, "JUMP %%while%u_cond", n);
    emit(g, "LABEL %%while%u_end", n);
    return true;
}

/* The hidden variables of a for loop whose control variable has number id:
 * the bound and the step, evaluated once before the first iteration. '%'
 * keeps them apart from user names, see the top of the file. */
/*
 * AI refactored and tested
 */
static Binding for_bound(unsigned id)
{
    Binding b = {"%to", id, false};
    return b;
}

/*
 * AI refactored and tested
 */
static Binding for_step(unsigned id)
{
    Binding b = {"%step", id, false};
    return b;
}

/* Jumps to %for<n>_end when control variable i has passed the bound: for an
 * ascending range i > to (i >= to for until), for a descending one i < to
 * (i <= to for until). */
/*
 * AI refactored and tested
 */
static void gen_for_exit(Gen* g, unsigned n, const Binding* i,
                         const Binding* to, bool until, bool down)
{
    fputs("PUSHS ", g->out);
    put_var(g, i);
    fputs("\nPUSHS ", g->out);
    put_var(g, to);
    fputc('\n', g->out);
    if (until)
    {
        /* past or at the bound: not (i < to), not (i > to) going down */
        emit(g, "%s", down ? "GTS" : "LTS");
        emit(g, "NOTS");
    }
    else
    {
        emit(g, "%s", down ? "LTS" : "GTS");
    }
    emit(g, "PUSHS bool@true");
    emit(g, "JUMPIFEQS %%for%u_end", n);
}

/* Generates a for loop over an Int range (CONTROL, Spec 5.3, p.11):
 *     <from> into i, <to> into %to, <step> into %step (1 without by)
 *     JUMPIFNEQ %for<n>_ok %step int@0     only for a step that is not a
 *     EXIT int@40                          literal: zero is runtime error 40
 *     LABEL %for<n>_ok
 *     LABEL %for<n>_cond
 *     <exit test, see gen_for_exit>        both directions, chosen by the
 *                                          sign of a step that is not a
 *                                          literal
 *     <guard>, PUSHS bool@false, JUMPIFEQS %for<n>_next   for each guard
 *     <body>
 *     LABEL %for<n>_next
 *     ADD i i %step
 *     JUMP %for<n>_cond
 *     LABEL %for<n>_end
 * The bounds and the step are evaluated once, in the enclosing scope, so
 * `for i <- i to 10` reads the outer i. The control variable is a local of
 * its own, visible in the guards and the body only; nothing else can write
 * it (error 7), so it doubles as the counter. False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_for(Gen* g, const Node* stmt)
{
    unsigned n = ++g->label_count;
    /* numbered in the same order as declare_locals */
    Binding i = {stmt->for_stmt.name, ++g->var_count, false};
    Binding to = for_bound(i.id);
    Binding step = for_step(i.id);
    const Node* step_expr = stmt->for_stmt.step;
    bool until = stmt->for_stmt.range == RANGE_UNTIL;

    if (!gen_store(g, &i, stmt->for_stmt.from) ||
        !gen_store(g, &to, stmt->for_stmt.to))
    {
        return false;
    }
    bool literal_step = step_expr == NULL || step_expr->kind == N_INT_LIT;
    if (step_expr == NULL)
    {
        fputs("MOVE ", g->out);
        put_var(g, &step);
        fputs(" int@1\n", g->out);
    }
    else if (!gen_store(g, &step, step_expr))
    {
        return false;
    }
    if (!literal_step)
    {
        fprintf(g->out, "JUMPIFNEQ %%for%u_ok ", n);
        put_var(g, &step);
        fputs(" int@0\n", g->out);
        emit(g, "EXIT int@40");
        emit(g, "LABEL %%for%u_ok", n);
    }

    emit(g, "LABEL %%for%u_cond", n);
    if (literal_step)
    {
        bool down = step_expr != NULL && step_expr->int_lit.value < 0;
        gen_for_exit(g, n, &i, &to, until, down);
    }
    else
    {
        fputs("PUSHS ", g->out);
        put_var(g, &step);
        fputc('\n', g->out);
        emit(g, "PUSHS int@0");
        emit(g, "LTS");
        emit(g, "PUSHS bool@true");
        emit(g, "JUMPIFEQS %%for%u_down", n);
        gen_for_exit(g, n, &i, &to, until, false);
        emit(g, "JUMP %%for%u_body", n);
        emit(g, "LABEL %%for%u_down", n);
        gen_for_exit(g, n, &i, &to, until, true);
        emit(g, "LABEL %%for%u_body", n);
    }

    size_t outer = g->binding_count;
    if (!bind(g, i))
    {
        return false;
    }
    for (const Node* guard = stmt->for_stmt.guards.head; guard != NULL;
         guard = guard->next)
    {
        if (!gen_expr(g, guard))
        {
            return false;
        }
        emit(g, "PUSHS bool@false");
        emit(g, "JUMPIFEQS %%for%u_next", n);
    }
    if (!gen_branch(g, stmt->for_stmt.body))
    {
        return false;
    }
    g->binding_count = outer;

    emit(g, "LABEL %%for%u_next", n);
    fputs("ADD ", g->out);
    put_var(g, &i);
    fputc(' ', g->out);
    put_var(g, &i);
    fputc(' ', g->out);
    put_var(g, &step);
    fputc('\n', g->out);
    emit(g, "JUMP %%for%u_cond", n);
    emit(g, "LABEL %%for%u_end", n);
    return true;
}

/* Generates the statements of a block in a scope of their own. False on
 * failure. */
/*
 * AI refactored and tested
 */
static bool gen_block(Gen* g, const Node* block)
{
    size_t outer = g->binding_count;
    for (const Node* stmt = block->block.stmts.head; stmt != NULL;
         stmt = stmt->next)
    {
        if (!gen_stmt(g, stmt))
        {
            return false;
        }
    }
    g->binding_count = outer;
    return true;
}

/*
 * AI refactored and tested
 */
static bool gen_value_body(Gen* g, const Node* body);

/* Generates the last statement of a body whose value is used and leaves the
 * value on the data stack. A last if with else gives the value of the branch
 * taken. A return leaves the function, so it needs no value; neither does
 * any other statement, which semantic analysis accepts only in a branch that
 * never completes. False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_value_stmt(Gen* g, const Node* stmt)
{
    switch (stmt->kind)
    {
    case N_EXPR_STMT:
        return gen_expr(g, stmt->expr_stmt.expr);
    case N_IF_STMT:
        if (stmt->if_stmt.else_body != NULL)
        {
            return gen_if_value(g, stmt->if_stmt.cond, stmt->if_stmt.then_body,
                                stmt->if_stmt.else_body);
        }
        return gen_stmt(g, stmt);
    default:
        return is_statement(stmt) ? gen_stmt(g, stmt) : gen_expr(g, stmt);
    }
}

/* Generates a body whose value is used: a one-line body, or a block whose
 * statements run in a scope of their own and whose last statement gives the
 * value (Spec 2.3 rule 2). False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_value_body(Gen* g, const Node* body)
{
    if (body->kind != N_BLOCK)
    {
        return gen_value_stmt(g, body);
    }
    const Node* stmt = body->block.stmts.head;
    if (stmt == NULL)
    {
        return unsupported(body);
    }
    size_t outer = g->binding_count;
    for (; stmt->next != NULL; stmt = stmt->next)
    {
        if (!gen_stmt(g, stmt))
        {
            return false;
        }
    }
    bool ok = gen_value_stmt(g, stmt);
    g->binding_count = outer;
    return ok;
}

/* Generates an if whose value is used (CONTROL, Spec 5.3, p.11): an if
 * expression, or an if with else ending a body that gives a value. The
 * layout is that of the if statement, only each branch leaves its value on
 * the data stack, so exactly one value is there after LABEL %if<n>_end. The
 * branches already have the same type, semantic analysis converted an Int
 * branch of a Double if. False on failure, or without else, which semantic
 * analysis rejects. */
/*
 * AI refactored and tested
 */
static bool gen_if_value(Gen* g, const Node* cond, const Node* then_body,
                         const Node* else_body)
{
    if (else_body == NULL)
    {
        return unsupported(cond);
    }
    unsigned n = ++g->label_count;
    if (!gen_expr(g, cond))
    {
        return false;
    }
    emit(g, "PUSHS bool@false");
    emit(g, "JUMPIFEQS %%if%u_else", n);
    if (!gen_value_body(g, then_body))
    {
        return false;
    }
    emit(g, "JUMP %%if%u_end", n);
    emit(g, "LABEL %%if%u_else", n);
    if (!gen_value_body(g, else_body))
    {
        return false;
    }
    emit(g, "LABEL %%if%u_end", n);
    return true;
}

/* Generates one statement of a function body. False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_stmt(Gen* g, const Node* stmt)
{
    switch (stmt->kind)
    {
    case N_VAR_DEF:
    {
        /* Numbered in the same order as declare_locals; the value is computed
         * before the new name becomes visible. */
        Binding b = {stmt->var_def.name, ++g->var_count, false};
        return gen_store(g, &b, stmt->var_def.init) && bind(g, b);
    }
    case N_ASSIGN:
    {
        const Binding* b = resolve(g, stmt->assign.name);
        return b != NULL && gen_store(g, b, stmt->assign.value);
    }
    case N_EXPR_STMT:
        return gen_discard(g, stmt->expr_stmt.expr);
    case N_RETURN_STMT:
        return gen_return(g, stmt);
    case N_IF_STMT:
        return gen_if(g, stmt);
    case N_WHILE_STMT:
        return gen_while(g, stmt);
    case N_FOR_STMT:
        return gen_for(g, stmt);
    case N_BLOCK:
        return gen_block(g, stmt);
    default:
        /* Any other node is an expression standing as a statement */
        return gen_discard(g, stmt);
    }
}

/*
 * AI refactored and tested
 */
static void declare_locals(Gen* g, const Node* node);

/* declare_locals for every argument of every argument list */
/*
 * AI refactored and tested
 */
static void declare_in_args(Gen* g, const List* arg_lists)
{
    for (const Node* list = arg_lists->head; list != NULL; list = list->next)
    {
        for (const Node* arg = list->arg_list.args.head; arg != NULL;
             arg = arg->next)
        {
            declare_locals(g, arg);
        }
    }
}

/* Emits a DEFVAR for every variable definition in node, a statement or an
 * expression, nested blocks included - a branch of an if expression can be a
 * block with definitions of its own (CONTROL). Must number definitions in the
 * same order as the generator visits them: a definition before its
 * initializer, operands left to right, condition before branches. A node
 * kind that gains a nested block in the generator needs the same recursion
 * here. */
/*
 * AI refactored and tested
 */
static void declare_locals(Gen* g, const Node* node)
{
    if (node == NULL)
    {
        return;
    }
    switch (node->kind)
    {
    case N_BLOCK:
        for (const Node* s = node->block.stmts.head; s != NULL; s = s->next)
        {
            declare_locals(g, s);
        }
        break;
    case N_VAR_DEF:
    {
        Binding b = {node->var_def.name, ++g->var_count, false};
        fputs("DEFVAR ", g->out);
        put_var(g, &b);
        fputc('\n', g->out);
        declare_locals(g, node->var_def.init);
        break;
    }
    case N_ASSIGN:
        declare_locals(g, node->assign.value);
        break;
    case N_EXPR_STMT:
        declare_locals(g, node->expr_stmt.expr);
        break;
    case N_RETURN_STMT:
        declare_locals(g, node->return_stmt.value);
        break;
    case N_IF_STMT:
        declare_locals(g, node->if_stmt.cond);
        declare_locals(g, node->if_stmt.then_body);
        declare_locals(g, node->if_stmt.else_body);
        break;
    case N_IF_EXPR:
        declare_locals(g, node->if_expr.cond);
        declare_locals(g, node->if_expr.then_body);
        declare_locals(g, node->if_expr.else_body);
        break;
    case N_WHILE_STMT:
        /* The body's locals are declared once, here, never inside the loop */
        declare_locals(g, node->while_stmt.cond);
        declare_locals(g, node->while_stmt.body);
        break;
    case N_FOR_STMT:
    {
        /* Same order as gen_for: the control variable with its bound and
         * step first, then the bounds, the guards and the body */
        unsigned id = ++g->var_count;
        Binding parts[] = {
            {node->for_stmt.name, id, false}, for_bound(id), for_step(id)};
        for (size_t k = 0; k < sizeof parts / sizeof parts[0]; k++)
        {
            fputs("DEFVAR ", g->out);
            put_var(g, &parts[k]);
            fputc('\n', g->out);
        }
        declare_locals(g, node->for_stmt.from);
        declare_locals(g, node->for_stmt.to);
        declare_locals(g, node->for_stmt.step);
        for (const Node* guard = node->for_stmt.guards.head; guard != NULL;
             guard = guard->next)
        {
            declare_locals(g, guard);
        }
        declare_locals(g, node->for_stmt.body);
        break;
    }
    case N_BIN_OP:
        declare_locals(g, node->bin_op.lhs);
        declare_locals(g, node->bin_op.rhs);
        break;
    case N_UNARY_OP:
        declare_locals(g, node->unary_op.operand);
        break;
    case N_CAST:
        declare_locals(g, node->cast.operand);
        break;
    case N_CALL:
        declare_in_args(g, &node->call.arg_lists);
        break;
    case N_MEMBER:
        declare_locals(g, node->member.receiver);
        declare_in_args(g, &node->member.arg_lists);
        break;
    default:
        break;
    }
}

/* Generates a function body: a single expression (single-line form) or a
 * block whose last statement, if it is an expression or a call, gives the
 * result (Spec 2.3 rule 2). Any other last statement leaves () or has
 * returned already. False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_body(Gen* g, const Node* body)
{
    if (body == NULL)
    {
        return true;
    }
    if (body->kind != N_BLOCK)
    {
        return gen_result(g, body);
    }

    for (const Node* stmt = body->block.stmts.head; stmt != NULL;
         stmt = stmt->next)
    {
        bool ok;
        if (stmt->next != NULL)
        {
            ok = gen_stmt(g, stmt);
        }
        else if (stmt->kind == N_EXPR_STMT)
        {
            ok = gen_result(g, stmt->expr_stmt.expr);
        }
        else if (stmt->kind == N_IF_STMT && !g->returns_unit)
        {
            /* with CONTROL a last if is an expression (Spec 2.3 rule 3) */
            ok = gen_value_stmt(g, stmt);
        }
        else if (is_statement(stmt))
        {
            ok = gen_stmt(g, stmt);
        }
        else
        {
            ok = gen_result(g, stmt);
        }
        if (!ok)
        {
            return false;
        }
    }
    return true;
}

/* Makes the parameters visible as LF@%p1, LF@%p2, ... in the order of all
 * the parameter lists; the receiver of an extension method, unless NULL,
 * comes first. False if allocation fails. */
/*
 * AI refactored and tested
 */
static bool bind_params(Gen* g, const Node* receiver, const List* param_lists)
{
    unsigned n = 0;
    if (receiver != NULL)
    {
        Binding b = {receiver->param.name, ++n, true};
        if (!bind(g, b))
        {
            return false;
        }
    }
    for (const Node* list = param_lists->head; list != NULL; list = list->next)
    {
        for (const Node* param = list->param_list.params.head; param != NULL;
             param = param->next)
        {
            Binding b = {param->param.name, ++n, true};
            if (!bind(g, b))
            {
                return false;
            }
        }
    }
    return true;
}

/* Generates the code of a function or an extension method that follows its
 * label. The caller prepares TF with CREATEFRAME before CALL; the code turns
 * it into its LF and gives it back on return. False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_routine(Gen* g, const Node* receiver, const List* param_lists,
                        Type ret_type, const Node* body)
{
    emit(g, "PUSHFRAME");

    g->binding_count = 0;
    g->var_count = 0;
    g->returns_unit = ret_type == TY_UNIT;
    if (body != NULL)
    {
        declare_locals(g, body);
    }
    g->var_count = 0;

    if (!bind_params(g, receiver, param_lists) || !gen_body(g, body))
    {
        return false;
    }
    emit(g, "POPFRAME");
    emit(g, "RETURN");
    return true;
}

/* Generates one function definition. False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_function(Gen* g, const Node* func)
{
    emit(g, "LABEL $%s", func->func_def.name);
    return gen_routine(g, NULL, &func->func_def.param_lists,
                       func->func_def.ret_type, func->func_def.body);
}

/* Generates the methods of an extension block (EXTKW, Spec 5.9, p.16): each
 * one is a function $<Type>%<name> whose receiver is its first parameter,
 * see gen_method_call. False on failure. */
/*
 * AI refactored and tested
 */
static bool gen_extension(Gen* g, const Node* ext)
{
    const Node* receiver = ext->ext_block.receiver;
    if (receiver == NULL || receiver->kind != N_PARAM)
    {
        return unsupported(ext);
    }
    for (const Node* method = ext->ext_block.methods.head; method != NULL;
         method = method->next)
    {
        emit(g, "LABEL $%s%%%s", type_name(receiver->param.type),
             method->ext_method.name);
        if (!gen_routine(g, receiver, &method->ext_method.param_lists,
                         method->ext_method.ret_type, method->ext_method.body))
        {
            return false;
        }
    }
    return true;
}

/* Returns the single function marked @main, NULL (with a message) if there is
 * none or more than one - semantic analysis rejects both (Spec 2, p.4). */
/*
 * AI refactored and tested
 */
static const Node* find_main(const Node* program)
{
    const Node* main_func = NULL;
    for (const Node* item = program->program.items.head; item != NULL;
         item = item->next)
    {
        if (item->kind != N_FUNC_DEF || !item->func_def.is_main)
        {
            continue;
        }
        if (main_func != NULL)
        {
            fprintf(stderr, "codegen: more than one @main function\n");
            return NULL;
        }
        main_func = item;
    }
    if (main_func == NULL)
    {
        fprintf(stderr, "codegen: missing @main function\n");
    }
    return main_func;
}

int codegen_generate(const Node* program, FILE* out)
{
    if (program == NULL || program->kind != N_PROGRAM || out == NULL)
    {
        return CODEGEN_ERR_INTERNAL;
    }
    const Node* main_func = find_main(program);
    if (main_func == NULL)
    {
        return CODEGEN_ERR_INTERNAL;
    }

    Gen g = {.out = out, .program = program};

    emit(&g, ".IFJcode26");
    emit(&g, "DEFVAR GF@%%tmp");
    emit(&g, "DEFVAR GF@%%lhs");
    emit(&g, "DEFVAR GF@%%rhs");
    emit(&g, "CREATEFRAME");
    emit(&g, "CALL $%s", main_func->func_def.name);
    emit(&g, "EXIT int@0");

    for (const Node* item = program->program.items.head; item != NULL;
         item = item->next)
    {
        bool ok;
        if (item->kind == N_FUNC_DEF)
        {
            ok = gen_function(&g, item);
        }
        else if (item->kind == N_EXT_BLOCK)
        {
            ok = gen_extension(&g, item);
        }
        else
        {
            ok = unsupported(item);
        }
        if (!ok)
        {
            free(g.bindings);
            return CODEGEN_ERR_INTERNAL;
        }
    }
    free(g.bindings);

    if (fflush(out) != 0 || ferror(out))
    {
        return CODEGEN_ERR_INTERNAL;
    }
    return CODEGEN_OK;
}
