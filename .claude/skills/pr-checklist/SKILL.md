---
name: pr-checklist
description: Runs the local quality gates required or recommended by Zadání §2.5/2.7 (clang-format compliance, optional static analysis, a clean `make build-check`/`make` build) against the changed C files before a PR/MR is opened. Use before opening a pull request, or when asked "is this ready for review" / "will this pass the gates".
---

# pr-checklist

Advisory only, per AGENT.md B8 — this reports what's wrong, it does not
auto-fix formatting or push anything. Offer to run a fix (e.g.
`clang-format -i`) only after the user confirms; never run it unasked.

Source: `Zadání_projektu_IFJ_a_IAL_2026_2027.pdf` §2.4–2.7 (p.5–6):
`clang-format` is mandatory, `-Wall -Wextra` + Cppcheck/clang-tidy + Valgrind
are recommended, the project must build with `make` on gcc 14/15/16 or clang
19/23 for x86_64, and every commit should leave the project compilable.

## 0. Figure out what changed

```bash
base="${1:-main}"
changed=$(git diff --name-only --diff-filter=ACM "$base"...HEAD -- '*.c' '*.h')
echo "$changed"
```

If `$changed` is empty, say so and stop — nothing to check. If no `$base`
was given and `main` doesn't exist as a ref, ask which branch to diff
against instead of guessing.

## 1. Formatting — mandatory (Zadání §2.5)

```bash
test -f .clang-format && echo "style config found" || echo "MISSING .clang-format — team must agree on one style (any built-in clang-format style is fine)"
for f in $changed; do
  clang-format --dry-run --Werror "$f" 2>&1 | sed "s|^|$f: |"
done
```

Report every file with a diff. Do not run `clang-format -i` without an
explicit yes from the user first.

## 2. Compiler warnings

Check whether the Makefile already builds with `-Wall -Wextra`:

```bash
grep -E '\-Wall|\-Wextra' Makefile 2>/dev/null || echo "Makefile does not enable -Wall -Wextra (recommended, not mandatory — Zadání §2.5)"
```

Don't edit the Makefile to add flags yourself — flag it and let the team
decide; changing build flags is a team convention decision, not a
drive-by fix (AGENT.md B8).

## 3. Static analysis — recommended, optional tools

Only run tools that are actually installed; skip silently-but-report if not:

```bash
command -v clang-tidy >/dev/null && clang-tidy $changed -- 2>&1 | head -100 || echo "clang-tidy not installed — skipping (recommended, not required)"
command -v cppcheck  >/dev/null && cppcheck --enable=warning,portability,performance $changed        || echo "cppcheck not installed — skipping (recommended, not required)"
```

## 4. Memory — recommended, needs a built binary and a real test input

Don't run Valgrind speculatively without a concrete test case; if the team
has a `tests/` directory with sample `.ifj26` programs, offer to run one
translation under Valgrind, but ask first if this repo doesn't already have
that set up (running the built binary is a build+execute action, not
read-only).

## 5. Build

Prefer the team's own gate targets if they exist, since those are what the
team agreed matches the graded configuration:

```bash
if make -n build-check >/dev/null 2>&1; then
  make build-check
elif make -n check >/dev/null 2>&1 && make -n build >/dev/null 2>&1; then
  make check && make build
elif [ -f Makefile ]; then
  make
else
  echo "No Makefile yet — required at final submission (Zadání §2.7), but if the project is still early-stage this is expected. Don't create one unasked."
fi
```

Confirm the build actually used gcc/clang (not some other toolchain) and
targets x86_64, since the assignment says the reference build is on Merlin's
compilers specifically (Zadání §2.7, p.6) — "it works on my machine" on a
different compiler/arch is explicitly not a valid defense.

## Report

One line per gate: pass / fail+why / skipped+why. End with a single
plain-language verdict — ready to open the PR, or the smallest list of things
to fix first. Don't pad with unrequested suggestions outside these gates
(scope creep back into a full code review belongs in the `code-review` skill,
not here).
