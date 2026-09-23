---
name: spec-lookup
description: Cite-grounded lookup in the IFJ26/IFJcode26 project's governing PDFs (Zadání_projektu_IFJ_a_IAL_2026_2027.pdf and Specifikace_IFJ26_a_IFJcode26.pdf) via pre-extracted, page-numbered text dumps, so every answer about language/target/process rules points at an exact page instead of being re-derived from memory or re-read from the PDF each time. Use whenever asked a factual question about IFJ26 syntax/semantics, IFJcode26 instructions, error codes, or project/grading/submission rules — before answering from general knowledge or from an earlier PDF read.
---

# spec-lookup

Ground-truth lookup for AGENT.md §1's source hierarchy. Never answer a
language/target/process question from memory when this skill can produce an
exact page citation in a few seconds.

## Why this exists instead of re-reading the PDFs

Re-reading a 25-page PDF for every citation is slow and drifts (page numbers
get misremembered, sections get paraphrased instead of quoted). This skill
greps pre-extracted plain-text mirrors of the two governing PDFs, computed
once with `pdftotext -layout`, which preserves page breaks as form-feed
(`\f`) characters — so page numbers can be recovered exactly.

## Setup (one-time, already done — verify staleness before trusting)

The text mirrors live at:

- `.ai/spec-text/zadani.txt` ← `Zadání_projektu_IFJ_a_IAL_2026_2027.pdf`
- `.ai/spec-text/specifikace.txt` ← `Specifikace_IFJ26_a_IFJcode26.pdf`

Before relying on them, check they're not stale (source PDF replaced/updated
without regenerating the mirror):

```bash
for pair in "Zadání_projektu_IFJ_a_IAL_2026_2027.pdf:.ai/spec-text/zadani.txt" \
            "Specifikace_IFJ26_a_IFJcode26.pdf:.ai/spec-text/specifikace.txt"; do
  pdf="${pair%%:*}"; txt="${pair##*:}"
  [ "$pdf" -nt "$txt" ] && echo "STALE: $txt — regenerate" || echo "OK: $txt"
done
```

If stale or missing, regenerate:

```bash
mkdir -p .ai/spec-text
pdftotext -layout "Zadání_projektu_IFJ_a_IAL_2026_2027.pdf" .ai/spec-text/zadani.txt
pdftotext -layout "Specifikace_IFJ26_a_IFJcode26.pdf" .ai/spec-text/specifikace.txt
```

## Lookup workflow

1. **Search with page numbers attached**, using the form-feed-counting
   pattern (form feeds mark page boundaries; page = feeds-seen-so-far + 1):

   ```bash
   awk 'BEGIN{p=1} /\f/{p++} {print p"\t"$0}' .ai/spec-text/zadani.txt \
     | grep -in "<search term>"
   ```

   Swap in `.ai/spec-text/specifikace.txt` for language/target questions.
   Try a few phrasings — Czech legal/technical prose doesn't always match
   the obvious English keyword (e.g. search `odsazení` not `indentation`,
   `návratový kód` not `error code`).

2. **Read a few lines of context** around the hit (`grep -A5 -B2`, or open
   the surrounding lines with the line numbers `awk` printed) — a single
   matched line is rarely the whole rule.

3. **Cite it** in the format AGENT.md §1 expects:
   - `Zadání §<section-number-if-visible-nearby>, p.<page>`
   - `Spec §<section-number-if-visible-nearby>, p.<page>`

   If no section number is visible near the hit, cite the page alone —
   don't guess a section number.

4. **If nothing matches** after a couple of phrasing attempts: say plainly
   that it's not in either document, and point at the escalation path from
   AGENT.md §1 (course forum, `#ifj-public` Discord, cvičící/garant). Do not
   fill the gap with a guess presented as fact.

## Boundaries

This skill only locates and quotes existing text — it never edits the PDFs
or the text mirrors' content, and it never substitutes for reading the
`.ai/*` reference PDFs (LL-table example, precedence-table example, teamwork
handbook), which are not mirrored here since they aren't cited page-by-page
the way the two core documents are. If a question is about one of those, read
the PDF directly (it's short) and apply the caveats from AGENT.md §4.
