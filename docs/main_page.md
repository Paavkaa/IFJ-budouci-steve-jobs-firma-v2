# IFJ26 translator {#mainpage}

Translation of the imperative language **IFJ26** into the target language
**IFJcode26**. This page is the entry point of the generated API reference;
the language rules themselves are in `Specifikace_IFJ26_a_IFJcode26.pdf` and
the assignment in `Zadání_projektu_IFJ_a_IAL_2026_2027.pdf`.

## Building the reference

~~~{.sh}
make docs           # HTML into docs/generated/html (gitignored)
make docs-strict    # also fails on any undocumented member
~~~

Requires `doxygen`; `graphviz` is optional and only needed for the call graphs.

## Phases

The translator is a single pass over the token stream, handing off through an
AST:

~~~
stdin ──lexer──▶ tokens ──parser──▶ AST ──semantic──▶ annotated AST ──codegen──▶ IFJcode26
~~~

| Module | Sources | State |
|--------|---------|-------|
| Lexer | `lexer.c`, `lexer.h`, `lexer_internal.h` | implemented, finite automaton per token |
| Expression parser | `parser_expr.c`, `parser_expr.h` | implemented, precedence table + reduction rules |
| AST | `ast.c`, `ast.h` | implemented, arena-allocated nodes |
| Hash table | `hashtable.c`, `hashtable.h` | implemented, open addressing (Zadání 2.1, TRP-izp) |
| Statement parser | `parser.c`, `parser.h` | placeholder, awaiting the LL parser |
| Semantic analysis | `semantic.c`, `semantic.h` | placeholder, planned as a two-pass AST annotator (#132) |
| Symbol table | `symtable.c`, `symtable.h` | placeholder, will sit on the hash table |
| Code generation | `codegen.c`, `codegen.h` | placeholder, awaiting the parser's AST contract |
| Driver | `main.c` | temporary lexer drain, replaced once the parser lands |

The placeholder modules carry a single definition each so the link succeeds;
their headers are undocumented on purpose. Documenting them now would only
collide with the parser and codegen branches in flight, so they are covered
after those land. `main.c` is documented as what it currently is, not as what
it will become.

## Design documents

Written by hand rather than generated, and the authority on anything the API
reference and the code disagree about:

- `docs/ll_grammar.md` — the LL grammar the statement parser implements
- `docs/precedencni_tabulka.md` — precedence table deciding *when* to reduce
- `docs/pravidla_redukce.md` — reduction rules deciding *what* to reduce to
- `docs/extensions.md` — the implemented extension set

## Conventions used in these comments

- Ownership is stated at every boundary: who allocates, who frees. The lexer
  allocates `attr.str` for `TOKEN_ID` and `TOKEN_STRING_LIT` and the parser
  frees it; AST names live in the arena until `ast_release_all()`.
- `beware:` marks a trap that is easy to hit and hard to diagnose — the probe
  cursor going stale across a rehash, `HT_DUPLICATE` not taking ownership of
  the rejected value, and so on.
- Error codes reference the specification (Spec 6) by number: 1 lexical, 2
  syntax, 3 semantics, 99 allocation.
