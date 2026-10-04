# Konvence

Aby si každý nejel svoje. Nic víc než tohle není potřeba.

**Jazyk:** názvy (commit subject, větev, issue, PR) anglicky, lowercase, rozkazovacím způsobem
("add", "fix"). Volný text (body, popisy) česky nebo anglicky.

**Typy** – společné pro commity, větve i PR:

`feature` · `fix` · `docs` · `refactor` · `test` · `build` · `ci` · `chore` · `perf` · `style` · `revert`

**Scope** (u commitů, volitelný): `lexer` · `parser` · `semantic` · `symbol-table` · `codegen` · `tests` · `docs` · `build` · `ci`

## Commit

```text
<type>(<scope>): <description>

[body – proč, ne co; jen když to není zřejmé z diffu]

[Refs: #123  |  Closes: #123]
```

```text
feat(parser): add precedence rule for unary operators
fix(codegen): correct target-code CALL argument order
docs: add target-code instruction mapping
```

- Jeden commit = jedna logická změna.
- Breaking change: `feat(symbol-table)!: remove implicit global lookup`
  (volitelně `BREAKING CHANGE:` ve footeru s tím, co musí volající změnit).
- Žádné `fix`, `update`, `WIP`, `final final`.

## Větev

```text
<type>/<issue-id>-<short-description>     # feat/123-parser-unary
<type>/<short-description>                # chore/update-ci  (bez issue)
```

Lowercase, slova přes `-`, bez diakritiky a mezer.

## Issue

Název: `Add unary minus support to parser`

Tělo musí mít minimálně **popis** a **akceptační kritéria** (checkboxy, konkrétní a měřitelné).

Zavírá se, až jsou kritéria splněná a PR je mergnutý. Co se neudělá, se před zavřením
vyhodí z kritérií nebo přesune do nového issue.

## Pull request

Název: `feature#123: add unary minus support`

Tělo musí mít minimálně **souhrn**, **změny**, **jak se to testovalo**.

- Jeden PR = jedna logická změna, jde zkontrolovat samostatně.
- Merge přes **Squash and merge** (PR title se stává commitem na `main`).
- Do `main` se necommituje přímo, všechno jde přes PR + review + zelené CI.
- Projekt musí být přeložitelný po každém commitu na `main` (Zadání §2.4).

## Workflow

```text
Issue → Branch → Commits → PR → Review + CI → Squash merge → Issue closed
```

[Conventional Commits 1.0.0](https://www.conventionalcommits.org/en/v1.0.0/)
