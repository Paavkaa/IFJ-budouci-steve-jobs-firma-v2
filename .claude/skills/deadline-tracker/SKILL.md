---
name: deadline-tracker
description: Prints days-remaining countdowns to the IFJ/IAL project's key dates (variant registration, trial submission, final submission, doc drop-off, defenses) from Zadání_projektu_IFJ_a_IAL_2026_2027.pdf. Use when asked "how much time is left", "when is X due", for sprint/standup planning, or before recommending any scope/timeline decision.
---

# deadline-tracker

Single source of truth: `Zadání_projektu_IFJ_a_IAL_2026_2027.pdf` §1 (p.1–2),
mirrored in `AGENT.md` §6. If the two ever disagree, re-check the PDF (or
[spec-lookup](../spec-lookup/SKILL.md)) — the course can amend the assignment
— and fix `AGENT.md` §6 to match.

## Dates

| Milestone | Date |
|---|---|
| Variant registration (`vv-BVS` / `TRP-izp`) | 2026-09-30 23:59:00 |
| Optional trial submission | 2026-11-19 23:59:59 |
| Optional second trial submission (if offered) | 2026-11-25 08:00:00 |
| **Final submission** | **2026-11-27 11:59:59** |
| Printed documentation drop-off window opens | 2026-11-26 08:00:00 |
| Printed documentation drop-off window closes | 2026-12-01 08:00:00 |

Defenses run in weeks 12–13 of the semester — no fixed calendar date in the
assignment; check IS VUT for the personal defense slot once scheduled.

## How to run it

```bash
now=$(date +%s)
while IFS='|' read -r label ts; do
  [ -z "$label" ] && continue
  target=$(date -d "$ts" +%s)
  diff=$(( (target - now) / 86400 ))
  if [ "$diff" -lt 0 ]; then
    printf '%-45s PASSED (%d days ago)\n' "$label" "$(( -diff ))"
  else
    printf '%-45s %d days\n' "$label" "$diff"
  fi
done <<'EOF'
Variant registration|2026-09-30 23:59:00
Optional trial submission|2026-11-19 23:59:59
Optional second trial submission|2026-11-25 08:00:00
FINAL SUBMISSION|2026-11-27 11:59:59
Doc drop-off opens|2026-11-26 08:00:00
Doc drop-off closes|2026-12-01 08:00:00
EOF
```

## Reporting

- Lead with whichever future date is soonest; call it out clearly if it's
  under 7 days away.
- Don't silently skip a passed milestone — say it passed (useful for
  checking whether the team used the optional trial submission: Zadání p.2
  warns that *not* using it counts as an aggravating factor if the team later
  contests the final grade).
- This is a planning aid, not a nag loop — report once per ask, don't
  re-print the whole table unprompted on unrelated questions.
