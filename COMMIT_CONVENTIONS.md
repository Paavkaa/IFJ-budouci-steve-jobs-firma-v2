# Conventional Commits

## Základní formát

```text
<type>[optional scope][!]: <description>

[optional body]

[optional footer(s)]
```

Nejčastěji bude commit vypadat jednoduše takto:

```text
feat(auth): add password reset flow
```

nebo:

```text
fix(api): handle missing user id
```

---

## Typy commitů

| Typ | Kdy použít | Příklad |
| --- | --- | --- |
| `feat` | Nová funkcionalita | `feat(parser): add support for function expressions` |
| `fix` | Oprava chyby | `fix(codegen): correct IFJcode26 CALL argument order` |
| `docs` | Změny dokumentace | `docs: add IFJcode26 instruction mapping` |
| `style` | Formátování bez změny chování kódu | `style: format lexer whitespace` |
| `refactor` | Refactoring bez nové funkce nebo opravy bugu | `refactor(semantic): simplify type checking` |
| `perf` | Zlepšení výkonu | `perf(parser): improve precedence table lookup` |
| `test` | Přidání nebo úprava testů | `test(symbol-table): add collision resolution tests` |
| `build` | Build systém nebo dependencies | `build: update cmake for codegen` |
| `ci` | CI/CD konfigurace | `ci: add static analysis job` |
| `chore` | Údržba, která nespadá jinam | `chore: remove unused parser utilities` |
| `revert` | Vrácení předchozí změny | `revert: restore previous symbol-table implementation` |

---

## `scope`

Scope upřesňuje, které části projektu se commit týká.

```text
feat(auth): add OAuth login
fix(cart): prevent negative quantity
refactor(api): extract validation middleware
```

Scope je **volitelný**.

Doporučení:

- používej krátké názvy částí projektu,
- drž se stejných názvů napříč historií,
- typické scope mohou být např. `api`, `auth`, `ui`, `db`, `checkout`, `config`.

---

## Popis změny

Za `:` následuje krátký popis toho, co commit dělá.

```text
fix(auth): reject expired refresh tokens
```

Doporučený styl:

- stručně a konkrétně,
- popisuj změnu, ne proces práce,
- preferuj rozkazovací / akční formulaci,
- nepřidávej zbytečné věty typu `changes`, `updates`, `fix stuff`.

### Dobře

```text
feat(search): add filtering by category
fix(api): handle empty response body
docs: document local development setup
```

### Hůře

```text
update stuff
fix bug
some changes
WIP
final fix
```

---

## Breaking changes

Pokud commit obsahuje zpětně nekompatibilní změnu, označ ji pomocí `!`:

```text
feat(api)!: remove legacy authentication endpoint
```

Případně ji detailně popiš ve footeru:

```text
feat(api): replace legacy authentication

BREAKING CHANGE: clients must now authenticate using OAuth 2.0.
```

Obě varianty lze kombinovat:

```text
feat(api)!: replace legacy authentication

BREAKING CHANGE: clients must now authenticate using OAuth 2.0.
```

`BREAKING CHANGE` musí být ve footeru napsáno velkými písmeny.

---

## Body commitu

Pokud krátký popis nestačí, přidej po prázdném řádku body.

```text
fix(sync): prevent duplicate requests

Track the latest request id and ignore responses belonging
to older requests.
```

Body používej hlavně pro vysvětlení:

- proč byla změna potřeba,
- jaké chování se změnilo,
- důležitých technických souvislostí,
- kompromisů nebo netriviálních rozhodnutí.

Není nutné v něm znovu opisovat, **co** je vidět přímo z diffu.

---

## Footery

Footery se zapisují na konec commitu po prázdném řádku.

Například odkaz na issue:

```text
fix(checkout): prevent duplicate payment

Refs: #123
```

Více footerů:

```text
fix(api): prevent request race condition

Ignore responses from requests older than the latest active request.

Refs: #123
Reviewed-by: Jane Doe
```

Typický footer má formát:

```text
Token: value
```

Pokud token obsahuje více slov, používej místo mezer `-`:

```text
Reviewed-by: Jane Doe
```

Výjimkou je `BREAKING CHANGE`.

---

## Doporučení pro tento projekt

### 1. Jeden commit = jedna logická změna

Pokud commit současně opravuje bug, refaktoruje nesouvisející část kódu a přidává novou funkcionalitu, je lepší ho rozdělit.

Místo:

```text
feat: add export and fix login and refactor api
```

raději:

```text
feat(export): add CSV export
fix(auth): handle expired session
refactor(api): extract response mapper
```

### 2. Commit musí dávat smysl i bez otevření diffu

Dobrá commit message odpovídá alespoň na otázku:

> Co tento commit mění?

U složitějších změn by body mělo vysvětlit také:

> Proč byla změna potřeba?

### 3. Piš konzistentně

Doporučená konvence pro tento projekt:

```text
lowercase type + optional lowercase scope + krátký anglický popis
```

Například:

```text
feat(auth): add magic link login
```

### 4. Vyhýbej se šumu

Commit messages typu níže mají malou informační hodnotu:

```text
fix
fix fix
changes
update
cleanup
final
final final
WIP
```

### 5. Necommituj rozpracovaný chaos, pokud to není nutné

Před mergem nebo vytvořením PR je vhodné historii uklidit pomocí squashe nebo interactive rebase, pokud to workflow projektu umožňuje.

---

## Rychlá rozhodovací pomůcka

```text
Přidávám novou funkcionalitu?
└─ feat

Opravuji bug?
└─ fix

Měním pouze dokumentaci?
└─ docs

Pouze refaktoruji existující kód?
└─ refactor

Zlepšuji výkon?
└─ perf

Měním nebo přidávám testy?
└─ test

Měním build nebo dependencies?
└─ build

Měním CI/CD?
└─ ci

Pouze formátuji kód?
└─ style

Údržba, která nespadá jinam?
└─ chore

Ruším nebo měním veřejné API nekompatibilním způsobem?
└─ přidej ! nebo BREAKING CHANGE
```

---

## Cheat sheet

```text
feat(scope): add something
fix(scope): fix something
docs: update documentation
style: format code
refactor(scope): restructure existing code
perf(scope): improve performance
test(scope): add or update tests
build: update build system or dependencies
ci: update CI configuration
chore: maintenance task
revert: revert previous change
```

Breaking change:

```text
feat(scope)!: change public API
```

nebo:

```text
feat(scope): change public API

BREAKING CHANGE: describe what consumers must change.
```

---

## Kontrola před commitem

Před potvrzením commitu si zkontroluj:

- [ ] Je zvolen správný `type`?
- [ ] Pomůže `scope` zpřesnit, čeho se změna týká?
- [ ] Je description krátký a konkrétní?
- [ ] Obsahuje commit pouze jednu logickou změnu?
- [ ] Potřebuje změna vysvětlení v body?
- [ ] Je případný breaking change označen pomocí `!` nebo `BREAKING CHANGE:`?
- [ ] Má smysl přidat odkaz na issue / ticket?
- [ ] Je projekt sestavitelný a spustitelný s tímto commitem?

---

## Odkazy

- [Conventional Commits 1.0.0](https://www.conventionalcommits.org/en/v1.0.0/)
