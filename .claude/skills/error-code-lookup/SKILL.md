---
name: error-code-lookup
description: Look up what a translator exit code (0-10, 99) or ic26int interpreter exit code (0, 50-60, or a program's own EXIT value 0-49) means, and which compiler phase or IFJcode26 instruction is most likely at fault. Use whenever a student reports "my translator/interpreter exits with code N" or a test diff/CI run reports a nonzero exit code.
---

# error-code-lookup

Source: `Specifikace_IFJ26_a_IFJcode26.pdf` §6 (p.18, translator codes) and
§7.1 (p.18–19, `ic26int` interpreter codes). Reproduced here as static
reference data so a lookup doesn't require re-reading the PDF — verify
against the PDF (or [spec-lookup](../spec-lookup/SKILL.md)) if a code isn't
listed below or behavior seems inconsistent with this table.

## Translator (your C program) exit codes — Spec §6, p.18

| Code | Meaning | Phase to check first |
|---|---|---|
| 0 | Success | — |
| 1 | Lexical error (bad lexeme/comment/indentation structure) | Lexer / finite automaton |
| 2 | Syntax error (bad syntax, missing prolog, forbidden construct, broken indentation-block structure) | Recursive-descent / LL-table parser |
| 3 | Semantic error: undefined function/variable/type used; missing `@main` function | Semantic analysis, symbol table lookups |
| 4 | Semantic error: disallowed redefinition of function/variable/type | Semantic analysis, symbol table insertion |
| 5 | Semantic error: wrong argument count/type in a call, or disallowed `@main` parameters | Semantic analysis, function-call checking |
| 6 | Semantic error: type-compatibility or type-inference failure in an expression, assignment, initialization, return value, or control construct | Semantic analysis / expression type-checker (precedence analyzer output) |
| 7 | Semantic error: attempted write to an immutable (`val`) variable or formal parameter | Semantic analysis |
| 10 | Other semantic error (e.g. disallowed bare `return`, non-exhaustive `match`, zero-step range) | Semantic analysis |
| 99 | Internal translator error, not caused by the input program (e.g. allocation failure) | Your own robustness bugs, not the input |

If a single translation error plausibly fits more than one code, the spec
says the **more specific** code wins — don't default to a vague one.

## `ic26int` interpreter exit codes — Spec §7.1, p.18–19

| Code | Meaning | Phase/thing to check |
|---|---|---|
| 0 | Success | — |
| 50 | Bad interpreter CLI invocation | How you're invoking `ic26int`, not your codegen |
| 51 | Lexical/syntactic error in the IFJcode26 you generated | Codegen — malformed instruction text |
| 52 | Semantic error in generated IFJcode26 (redefined symbol/label, undefined label incl. at jump time) | Codegen — label/variable naming, jump targets |
| 53 | Runtime: wrong operand types for the instruction | Codegen — picked wrong instruction/operand type for the value |
| 54 | Runtime: access to a nonexistent variable (frame exists, variable doesn't — i.e. missing `DEFVAR`) | Codegen — frame/variable setup ordering |
| 55 | Runtime: frame doesn't exist (e.g. `PUSHFRAME`/`POPFRAME`/local-frame access with no frame prepared) | Codegen — `CREATEFRAME`/`PUSHFRAME`/`POPFRAME` sequencing |
| 56 | Runtime: missing value (uninitialized variable, empty data stack, empty call stack) | Codegen — read-before-write, unbalanced `PUSHS`/`POPS`, unbalanced `CALL`/`RETURN` |
| 57 | Runtime: bad operand value (division by zero, bad `EXIT` operand) | Codegen or the input program's own runtime behavior — check which |
| 58 | Runtime: bad string/array operation (out-of-range index, bad `GETCHAR`/`SETCHAR`/`ARRAYGET`/`ARRAYSET`) | Codegen — bounds-check emission, or this is a legitimate IFJ26 semantic error (code 40 is not a translator code — see below) |
| 60 | Internal interpreter error, not caused by your generated code | Not your bug — re-check the invocation and file first |

## Behavioral (not translator, not `ic26int`) code: 40

Spec §6 (p.18) reserves **exit code 40** for IFJ26 runtime/semantic errors
that can't be decided at compile time (out-of-bounds `head`/`tail`/index,
zero-step `List.range`, etc.) — your **generated IFJcode26** must contain an
explicit `EXIT int@40` for these cases; it is not an `ic26int` code from the
table above, and integer division by zero is a *runtime* error of the
generated program too (raises the corresponding `ic26int` code 57 when the
program you generated executes `IDIV`/`DIV`, since the spec explicitly says
not to guard against it at translation time).

## Reporting format

State: the code, what it means per the table, the most likely phase, and one
concrete next step ("show me the generated IFJcode26 around the point where
the FRAME instructions run" / "show me the minimal IFJ26 input and the exact
diff between expected and actual output"). Don't guess the root cause without
seeing the minimal repro — ask for it per AGENT.md §3 (debugging procedure,
step 3) if not already given.
