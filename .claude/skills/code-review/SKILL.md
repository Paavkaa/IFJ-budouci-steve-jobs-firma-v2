---
name: code-review
description: Two-axis review of a committed diff — Standards (AGENT.md boundaries, Zadání §2.2/§2.5 mandated methods and tooling, basic code-smell baseline) and Spec (does the diff match Specifikace_IFJ26_a_IFJcode26.pdf semantics and the team's own already-built grammar/tables). Findings only, no bulk rewrites. Use when asked to review a branch, PR, diff, or "is this ready", or before an obhajoba (defense) walkthrough of a module.
---

# code-review

Adapted from the two-axis pattern at aihero.dev/skills-code-review for this
project's rules. Explicitly sanctioned by the assignment itself: "zapojte AI
do procesu code review, ale nevypouštějte z něj člověka" — involve AI in code
review, but don't let the human out of the loop (Zadání §4, p.7). That's a
narrower permission than "write my code" — use it accordingly: this skill
finds and explains problems, it does not fix them in bulk.

## Two independent axes — don't conflate them

**Standards axis** — does the code follow this project's own rules,
independent of whether it's the "right" solution:

- AGENT.md B1–B8: is anything here actually AI-authored code that should have
  been decomposed instead, or output that crosses a boundary (bulk-generated
  phase, the symbol-table structure, a grammar/table, doc text)? Flag it —
  the presence of a big block that reads like a one-shot AI dump is itself a
  finding, separate from whether the code works.
- Zadání §2.2 (p.4): lexer must be a finite automaton; statement/control-flow
  syntax must use recursive descent or a predictive LL table; expressions
  must use precedence syntactic analysis with a precedence table. No
  lexer/parser generators (lex/flex/yacc/Bison) anywhere.
- Zadání §2.5 (p.5): must match the team's agreed `clang-format` style; no
  obvious memory leaks or undefined behavior in the diff; every function
  should carry a short interface/purpose comment; source files should keep
  the required header comment (project name, logins, authors who actually
  contributed to that file — p.5).
- Baseline smells worth flagging when present (keep this list short, don't
  pad a report with every theoretical smell): duplicated logic that should be
  one function, a function doing more than one clearly-nameable thing, deep
  nesting that a guard clause would flatten, a magic number that should be a
  named constant (especially spec-defined error/exit codes), state mutated
  through more paths than necessary for a compiler pass.

**Spec axis** — does the code actually implement what
`Specifikace_IFJ26_a_IFJcode26.pdf` requires for the construct it touches:

- Locate the relevant spec section for what the diff claims to implement
  (use [spec-lookup](../spec-lookup/SKILL.md) rather than recalling from
  memory) and check the diff against it clause by clause.
- Check against error-code correctness: does this code path raise the
  *specific* error code the spec assigns (see
  [error-code-lookup](../error-code-lookup/SKILL.md)), not a nearby vaguer
  one?
- Check the diff against the team's **own** previously-built grammar/LL
  table/precedence table/automaton if those exist in the repo — never
  substitute your own version of those to check against (AGENT.md B2). If
  they don't exist yet, say the review is incomplete without them rather than
  inventing a reference.

Each axis can pass while the other fails. A change that's beautifully
formatted but implements the wrong error code fails Spec and passes
Standards; a change that's spec-correct but dumped as one 300-line
AI-authored block fails Standards and passes Spec. Report both — don't
collapse them into one verdict.

## Required input

You need a fixed point to diff against (a branch name, `main`, a commit, or
`HEAD~n`) and a non-empty diff. If not given, ask — don't review uncommitted
working-tree changes silently; ask the user to specify the range or commit
first (uncommitted work is fine to review too, just confirm that's the
intent: `git diff` vs `git diff <base>...HEAD`).

## Report format

Two labeled blocks, `[STANDARDS]` and `[SPEC]`. Each finding: `file:line`,
one-sentence claim, the quoted hunk, and the exact rule/citation it violates
(AGENT.md letter, Zadání §, or Spec §+page). Close with the single worst
issue per axis — don't declare one overall winner; a change can be Standards-
clean and Spec-broken at the same time, and burying that under an aggregate
score hides it.

## Rules

- Findings are hypotheses to verify, not orders — say so, and don't loop
  re-running this until it comes back clean; each fix changes the diff and
  new judgment calls will appear every time.
- If a fix is proposed, it's illustrative only and stays under the AGENT.md
  B4 size cap (~20 lines) — this skill reviews, it does not rewrite modules.
- If asked to review the symbol-table module, the grammar/table
  construction, or documentation text: reviewing/critiquing is fine
  (explicitly how B2/B3 say AI *should* be involved — pressure-testing what
  the team built), generating replacement content for those is not — don't
  blur "here's what's wrong" into "here's the corrected version" for those
  specific artifacts.
