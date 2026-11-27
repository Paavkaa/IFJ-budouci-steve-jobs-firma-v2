# Osnova dokumentace

> Pracovní podklad pro autory, **není součástí PDF**. Říká, co má která sekce
> pokrýt, jak má být dlouhá a kdo ji píše; podrobné body s rozsahem jsou
> v `sekce/*.tex` a při `make` se vysází šedě do PDF. Text sekcí, diagramy a tabulky píše
> tým sám: AI nesmí generovat ani upravovat text dokumentace a nesmí fakticky
> připravovat KA, LL gramatiku, LL tabulku ani precedenční tabulku (Zadání §4,
> s. 8). Tuto osnovu a LaTeX kostru připravil Claude Code (Claude Opus 5.5).
> **Uvést v sekci 11.**

## Termíny (Zadání s. 2)

| Kdy | Co |
|---|---|
| **pá 27. 11. 11:59:59** | odevzdání archivu včetně `dokumentace.pdf` do IS VUT |
| čt 26. 11. až út 1. 12. 8:00 | vytištěná dokumentace na fakultu; **shodná s odevzdaným PDF**, A4 jednostranně, sešít v levém horním rohu |

Návrh harmonogramu:

- **st 25. 11.**: kostra do `main`, rozdělit sekce, začít překreslovat KA a diagram architektury.
- **čt 26. 11.**: všechny sekce v PR, LL tabulka a PT vysázené. Večer jeden člověk přečte celé PDF najednou.
- **pá 27. 11. dopoledne**: opravy, finální build, `is_it_ok.sh`, odevzdat s rezervou (cíl 10:00).

## Rozhodnutí (25. 11.)

- **LaTeX** (pdfLaTeX), jeden soubor na sekci v `sekce/`, aby čtyři lidé nekonfliktovali.
- **Doxygen do PDF nepatří.** Zadání chce u modulu jednu větu, ne referenci API.
  Na `main` je v `src/` 0 doxygen komentářů. Doxygen je případně jen HTML pro tým
  a přípravu na obhajobu (`Doxyfile` je na větvi `docs/96-doxygen`), ale před
  odevzdáním to nemá prioritu.
- **Sekce po fázích překladače**, formalismy (KA, LL, PT) leží u fáze, která je používá.
- **Bez úvodu.** Zadání §5: „je zbytečné projekt představovat či vysvětlovat, co
  projekt dělá“. První strana jsou povinné údaje, pak hned tým a architektura.
- **Diagram KA**: jeden, A4 na šířku, překreslený hustěji a s větším písmem.
- Jazyk: čeština s diakritikou.

## Pravidla psaní (Zadání §5, s. 9)

- Stručně a výstižně, žádná omáčka. Rovnou *jak* to funguje a *co neumí*.
- Žádné úryvky zdrojového kódu. Identifikátory sázet strojovým písmem přes `\id{...}`.
- Správná terminologie podle přednášek IFJ/IAL.
- Hodnotí se i stylistika, pochopitelnost, struktura a **sazba**.
- Diagramy a tabulky musí být **čitelné vytištěné na A4**. Písmo po vložení
  alespoň 8 pt. Diagramy vkládat jako vektorové PDF do `obrazky/` a zdroj
  (`.drawio`/`.svg`) commitnout vedle:
  `drawio -x -f pdf --crop -o obrazky/X.pdf X.drawio`
- Na obrázky a tabulky odkazovat z textu přes `\ref{}`.
- Česká typografie: za jednopísmennými předložkami a spojkami dávat nezlomitelnou
  mezeru (`v~`, `k~`, `s~`, `z~`, `a~`, `o~`, `u~`, `i~`).

## Povinné části → kde jsou (Zadání §5, s. 9)

| Požadavek | Sekce |
|---|---|
| jména, loginy, osobní čísla (vedoucí tučně), varianta, body, rozšíření, odkaz na repo | 1 |
| rozdělení práce + zdůvodnění odchylek v bodech | 2 |
| spolupráce, code review, schvalování PR, testování, styl formátování | 2 |
| blokové schéma architektury s datovými toky | 3 |
| diagram KA + slovní popis odchylek | 4 |
| LL gramatika, LL tabulka | 5 |
| precedenční tabulka | 6 |
| věta na dvojici `.c`/`.h` | 10 |
| popis využití AI | 11 |
| bibliografické citace převzatých zdrojů | 12 |

## Struktura a rozsah

Vlastníci podle přiřazení v GitHub issues k 25. 11.; **ověřit na poradě**
(během projektu se vlastnictví měnilo).

| # | Sekce | Soubor | Vlastník | Issue | Rozsah |
|---|---|---|---|---|---|
| 1 | Titulní strana | `01-titulni.tex` | Tereza Pavelková | #88 | 1 str. |
| 2 | Rozdělení práce a spolupráce | `02-tym.tex` | Tereza Pavelková | #86 | ½–¾ str. |
| 3 | Architektura | `03-architektura.tex` | Tereza Pavelková | #84 | ~1 str. |
| 4 | Lexikální analýza + KA | `04-lexer.tex` | Tereza Pavelková, Vojtěch Tmej (text); Adam Pytlík (KA) | #5, #6 | ½ + 1 (KA) + ⅓ str. |
| 5 | Syntaktická analýza + LL | `05-parser.tex` | Adam Pytlík (text, gramatika, tabulka) | #11, #12 | ⅓–½ + 1–1½ + 1½–2 str. |
| 6 | Výrazy + PT | `06-vyrazy.tex` | Vojtěch Tmej | #13–#15, #123 | ⅓ + ½ + ⅓ str. |
| 7 | Sémantická analýza | `07-semantika.tex` | Vojtěch Tmej | #132 | ⅓–½ str. |
| 8 | Tabulka symbolů | `08-tabulka-symbolu.tex` | Vojtěch Tmej (hashtable), Denis Pyš (symtable) | #16, #18, #40 | ⅓–½ str. |
| 9 | Generování kódu | `09-codegen.tex` | Denis Pyš | | ⅓–½ str. |
| 10 | Přehled modulů | `10-moduly.tex` | každý svůj řádek | #85 | ½ str. |
| 11 | Využití AI | `11-ai.tex` | všichni | #87 | ½ str. |
| 12 | Literatura | `12-literatura.tex` | všichni | | ¼ str. |

**Celkem asi 11–13 stran, z toho 5–6 stran tvoří diagramy a tabulky.** Je to horní
mez: co jde říct kratší větou, říct kratší větou.

---

## Pokyny k sekcím

Body s obsahem a rozsahem jsou **přímo v `sekce/*.tex` v blocích
`\begin{osnova}[vlastník, celkový rozsah] … \end{osnova}`** pod nadpisem, ke
kterému patří. Při `make` se vysází do `dokumentace.pdf` šedě a menším písmem,
takže je při psaní vidět, co ještě chybí. V buňkách tabulky modulů je místo
bloku krátká poznámka `\osn{…}`.

Autor napíše text pod blok a po dopsání sekce blok `osnova` (nebo `\osn{…}`)
smaže. Body jsou témata a otázky, na které má text odpovědět, ne text
k opsání.

Rozsah je uvedený u každého bodu v hranatých závorkách: `[2–3 věty]`,
`[tabulka]`, `[diagram, ~1/2 strany]`. Pro představu při písmu 11 pt na A4:

| Rozsah | Přibližně |
|---|---|
| 1 strana | 30–35 vět (~500 slov) |
| ½ strany | 15–17 vět |
| ⅓ strany | 10–12 vět |
| ¼ strany | 7–8 vět |

Výjimkou je titulní strana (`01-titulni.tex`), která je předvyplněná. U ní
zbývá jen doplnit a ověřit body v jejím `% TODO`:

- Vedoucí je tučně. Musí to být vedoucí týmu v IS VUT; název týmu se generuje
  z jeho loginu (Zadání s. 1).
- Procenta musí sedět se souborem `rozdeleni` (Zadání §6.1, s. 10). Ten je
  zatím jen na nepushnuté větvi `docs/88-points-distribution`.
- Uvést jen rozšíření, která opravdu fungují (epiky #164–#168 jsou otevřené),
  s identifikátory přesně podle Specifikace, kap. 5.
- Obsah (`\tableofcontents`) přidat jen tehdy, pokud se vejde na první stranu.

---

## Sestavení

Arch Linux:

```bash
sudo pacman -S texlive-basic texlive-latex texlive-latexrecommended texlive-latexextra texlive-fontsrecommended texlive-langczechslovak
```

```bash
make -C docs/dokumentace
```

Vytvoří `docs/dokumentace/dokumentace.pdf` **s osnovou** (šedé body). Pracovní
verze pro psaní a review.

```bash
make -C docs/dokumentace final
```

Vytvoří `docs/dokumentace/final/dokumentace.pdf` **bez osnovy**: do archivu
a k tisku jde tenhle soubor. Obě varianty mají vlastní soubor, takže se
navzájem nepřepisují a `make` vždy přeloží tu, jejíž zdroje se změnily.

Alternativa je Overleaf: nahrát celý `docs/dokumentace/`, kompilátor pdfLaTeX,
hlavní soubor `dokumentace.tex`. Overleaf vysází verzi s osnovou; finální
verzi dá řádek `\def\finalni{}` na úplný začátek `dokumentace.tex` (pak ho
zase smazat). Změny vrátit do gitu.

## Kontrola před odevzdáním

- [ ] `grep -rnE 'begin\{osnova\}|\\osn\{|TODO' docs/dokumentace/sekce` nic nenajde
- [ ] do archivu jde `final/dokumentace.pdf` (z `make final`), ne pracovní verze s osnovou
- [ ] PDF se jmenuje `dokumentace.pdf` a je v kořeni archivu; zdroj (`docs/`) v archivu **není** (Zadání §5, §6)
- [ ] titulní strana: všichni členové, vedoucí tučně, varianta, body = `rozdeleni`, rozšíření = implementovaná, odkaz na repo
- [ ] všechny řádky tabulky „Povinné části“ výše jsou pokryté
- [ ] zkušební tisk strany s KA a s LL tabulkou je čitelný
- [ ] `is_it_ok.sh` na finálním archivu (#90)
- [ ] celé PDF přečetl jeden člověk najednou (terminologie, styl, konzistentní názvy)
- [ ] tisk je shodný s odevzdaným PDF, A4 jednostranně, sešitý vlevo nahoře, odnesený do út 1. 12. 8:00
