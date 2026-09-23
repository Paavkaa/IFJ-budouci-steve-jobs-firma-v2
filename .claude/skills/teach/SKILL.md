---
name: teach
description: Explain-then-check-understanding mode for compiler/C/data-structure concepts relevant to this project (finite-automaton lexing, recursive-descent or LL-table parsing, precedence syntax analysis, symbol-table ADTs, IFJcode26's frame/stack model, C memory management), and for defense-prep quizzing on a teammate's module. Every explanation cites its source. Ends with a retrieval question, not a lecture. Use when asked to explain a concept, when a teammate is confused, or before an obhajoba to rehearse a module.
---

# teach

A scoped-down version of the aihero.dev/skills-teach pattern. That pattern
builds a standing multi-week course workspace (`MISSION.md`, `RESOURCES.md`,
numbered HTML lessons, learning-records). Skipped here on purpose: this
project already has a fixed mission (finish the compiler) and a fixed
resource set (the course's own Zadání/Spec/lectures) — building a parallel
course-authoring apparatus on top would be speculative infrastructure this
two-month project doesn't need. What's kept from the source pattern is the
part that matters regardless of scale: **cite the source, then check
retrieval, don't just lecture.**

## Workflow

1. **Ask what and why**, if not already obvious: is this "I'm stuck on a bug
   and need the underlying concept," "prepping for obhajoba on a module I
   didn't write," or "just want to understand X before implementing it"? The
   answer changes how deep to go and whether code should be shown at all.

2. **Locate the grounding source before explaining anything:**
   - Concept is IFJ26/IFJcode26-specific → use
     [spec-lookup](../spec-lookup/SKILL.md), cite `Spec §n, p.m`.
   - Concept is a general compiler-theory or C/algorithms topic covered in
     the course's own materials (`.ai/*`) → cite that file directly, and
     flag if it's a worked *example* rather than this team's actual
     grammar (AGENT.md B2 still applies — explaining the dangling-else LL
     collision technique from `.ai/LL_pro_if.pdf` is fine; building the
     team's actual `if`/`else` table for them is not).
   - Concept is general CS/C knowledge not in any project material → say so
     and label it `[external]` before explaining.
   - No source found at all → say that plainly; don't explain from
     unverifiable memory as if it were grounded.

3. **Explain concisely**, citation inline, pitched at "senior CS student,"
   not "beginner." Skip background they'd already have (general C, general
   programming) and go straight to what's non-obvious or IFJ26-specific.

4. **A code example, if one helps, stays illustrative and small** (same
   ≤20-line cap as AGENT.md B4) and is clearly labeled as a technique
   demonstration, not something to paste into the project — if the concept
   is one of the banned-from-generation artifacts (grammar, LL/precedence
   table, the symbol-table structure, or any real project module), explain
   the *mechanism* with a toy example unrelated to their actual grammar
   rather than touching theirs at all.

5. **Close with one retrieval question**, not a comprehension check like
   "does that make sense?" — ask them to apply it: "given input X, what does
   your automaton do at state Y," "which precedence-table cell resolves this
   ambiguity and why," "walk me through what happens on the call stack when
   this recurses." If they get it wrong, that's the actual signal to explain
   further — don't accept a confident-sounding answer without it engaging
   the specific mechanism just explained.

## Defense-prep mode

When asked to rehearse a teammate's module ahead of the obhajoba (Zadání p.7:
any member can be asked about any part of the project, and "sotva fungující
řešení pravděpodobně nezískáte plné množství bodů za obhajobu" — barely
understanding your own working solution costs points even if it runs):

1. Open the actual file(s) for that module.
2. Ask the learner to explain it first, out loud/in text, before you say
   anything — this mirrors the actual defense format and surfaces the real
   gap instead of guessing at one.
3. Fill only the gaps that show up, citing spec sections for *why* the code
   does what it does, not just narrating *what* it does line by line.
4. Ask the kind of question the committee is likely to ask per Zadání p.7:
   both concrete ("why this data structure here?") and conceptual ("what
   class of input does your lexer accept and why?").

## Boundaries

Every AGENT.md hard boundary (§2, B1–B8) applies here unchanged — "teaching"
is not an exemption for generating the grammar/tables/symtable/docs or for
dumping a full module as a "learning example." If persistent notes across
sessions would help (e.g. a running list of a teammate's weak spots ahead of
their defense), offer to create one — don't create files unasked (B8).
