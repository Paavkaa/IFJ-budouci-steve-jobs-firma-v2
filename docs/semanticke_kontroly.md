# Sémantické kontroly IFJ26 — výtah ze specifikace

Pracovní reference pro implementaci `src/semantic.c`. Každý řádek je odkaz do
`Specifikace_IFJ26_a_IFJcode26.pdf` s číslem stránky, aby se při ladění
nehádalo, který kód kam patří.

> **Tohle není text dokumentace.** Je to index specifikace, ne popis našeho
> řešení — do `dokumentace.pdf` se nekopíruje. Tam patří vlastní popis návrhu,
> rozdělení modulů a zvolených struktur (Zadání §5, p.9). Použitelné je to jako
> checklist, že na žádnou kontrolu nezapomeneme.

Uzly v tabulkách odkazují na `NodeKind` / pole unionu v [`src/ast.h`](../src/ast.h),
jména funkcí na [`src/symtable.h`](../src/symtable.h).

## 1. Rozsah

Implementovaná rozšíření (viz [`extensions.md`](extensions.md)): `BOOLTHEN`,
`CONTROL`, `EXTKW`, `FUNEXP`, `INTERPOLATEDS`, `PARAMLISTS`, `VALMEM`.

Bez `ALGEBDT` a `LISTS`, takže **mimo rozsah** zůstává: union typy (`T1 | T2`),
aliasy přes `type`, `case class`, výraz `match`, `readIntMaybe` /
`readDoubleMaybe`, `List[T]` jako zdroj generátoru `for`. Odpovídá tomu i
`ast.h` — enum `Type` končí na `TY_BOOL` a žádný `N_MATCH` neexistuje.

## 2. Chybové kódy

Specifikace zná pouze kódy `1, 2, 3, 4, 5, 6, 7, 10, 99` (Spec §6, p.18).
**Kódy 8 a 9 v IFJ26 neexistují** — v žádném z obou PDF se nevyskytují.

| Kód | Význam |
|-----|--------|
| 3 | použití nedefinované funkce, proměnné nebo typu; chybějící funkce s `@main` |
| 4 | nepovolená redefinice funkce, proměnné, typu |
| 5 | nesprávný počet nebo typ argumentů při volání; nepovolené parametry `@main` |
| 6 | typová kompatibilita nebo odvození typu ve výrazu, přiřazení, inicializaci, návratové hodnotě či řídicí konstrukci |
| 7 | pokus o zápis do nemodifikovatelné proměnné nebo formálního parametru |
| 10 | ostatní sémantické chyby (nepovolený `return`, nulový krok rozsahu) |
| 99 | interní chyba překladače (selhání alokace) |

Pravidlo pro arbitráž, pokud by šlo použít víc kategorií: *„má přednost
konkrétnější kód uvedený níže"* (Spec §6, p.18) — tj. **vyšší kód vyhrává**:
7 před 6, 6 před 4.

Běhové chyby se staticky neřeší — generuje se kód, který při interpretaci
skončí s návratovým kódem **40** (index mimo řetězec, `head` prázdného seznamu,
nulový krok ze složitějšího výrazu). Celočíselné dělení nulou se neošetřuje
vůbec.

## 3. Top level

| Kontrola | Uzel / pole | Chyba | Zdroj |
|---|---|---|---|
| chybí funkce s `@main` | `N_PROGRAM` | **3** | §2, p.4 |
| víc než jedna funkce s `@main` | `N_PROGRAM` | **4** | §2, p.4 |
| `@main` má parametr (i neprázdný seznam) | `func_def.is_main` | **5** | §2, p.4 |
| `@main` má návratový typ ≠ `Unit` | `func_def.is_main` | **6** | §2, p.4 |
| dvě definice funkce stejného jména (přetěžování není podporováno) | `N_FUNC_DEF` | **4** | §2.3, p.6 |
| jméno parametru duplicitní **napříč všemi** seznamy jedné funkce | `func_def.param_lists` | **4** | §5.10, p.17 |
| `extension` metoda stejného jména podruhé pro týž typ příjemce | `N_EXT_METHOD` | **4** | §5.9, p.16 |

Prolog `import ifj26.*` nemá sémantický význam, jeho absence je chyba **2**,
tedy věc parseru, ne semantiky (Spec §2, p.4).

## 4. Proměnné a rozsahy platnosti

| Kontrola | Uzel / pole | Chyba | Zdroj |
|---|---|---|---|
| typ nelze jednoznačně odvodit z inicializace | `N_VAR_DEF` | **6** | §2.2, p.5 |
| anotovaný typ nekompatibilní s výsledkem inicializace | `var_def.ann_type` | **6** | §2.2, p.5 |
| opakovaná definice ve **stejném** bloku | `N_VAR_DEF` | **4** | p.6 |
| použití proměnné před definicí nebo mimo její rozsah | `N_IDENT` | **3** | p.6 |
| zápis do `val` nebo do formálního parametru | `N_ASSIGN` | **7** | §2.2, p.5 |
| přiřazení hodnoty jiného typu, než má proměnná | `assign.value` | **6** | §2.2, p.5 |

Detaily, které se snadno přehlédnou:

- Inicializace je **vždy povinná**, u `val` i `var` (§2.2, p.5).
- Typ proměnné je po celou dobu její platnosti neměnný (§2.2, p.5).
- Shadowing v podbloku je **legální** — nová definice stejného jména překryje
  proměnnou nadřazeného bloku (§2.2, p.5). Proto scope **stack**, ne jedna
  tabulka; `scope_stack_lookup` hledá od nejvnitřnějšího scopu.
- Viditelnost je **od místa definice** do konce bloku, ne celý blok. Semantika
  proto vkládá záznam do scopu **až po** kontrole inicializátoru, takže
  `val x = x` najde vnější `x`, a není-li žádné, spadne na **3**. Žádný příznak
  „rozpracovaná proměnná" k tomu není potřeba (a `SymVar` ho nemá).
- Samostatný scope vytváří: tělo funkce, obě větve `if`, tělo `while`, tělo
  `for` (§2.4, §2.5, p.7).

## 5. Volání funkcí

| Kontrola | Uzel / pole | Chyba | Zdroj |
|---|---|---|---|
| nedefinovaná funkce | `N_CALL`, `N_CALL_STMT` | **3** | §6, p.18 |
| špatný počet argumentů nebo nekompatibilní typ (uživatelská i vestavěná) | `call.arg_lists` | **5** | p.9, §5.10 p.17 |
| špatný počet seznamů argumentů; vynechaný prázdný seznam | `call.arg_lists` | **5** | §5.10, p.17 |
| záměna `foo` / `foo()` — bezparametrická funkce není totéž jako funkce s prázdným seznamem | `N_CALL` | **5** | §5.10, p.17 |
| `x.twice()` nebo `x.foo` u rozšiřujících metod | `N_MEMBER` | **5** | §5.9, p.16 |
| VALMEM člen na nepodporovaném typu příjemce | `member.receiver` | **5** | §5.4, p.12 |

- Funkci lze volat **před** její lexikální definicí, podporována je i vzájemná
  rekurze (§2.3, p.6) — proto je `FuncTable` oddělená od scope stacku a plní se
  v prvním průchodu.
- Argumenty se předávají hodnotou a v těle se chovají jako nemodifikovatelné
  lokální proměnné, tj. zápis do nich je **7** (§2.3, p.6).
- S `FUNEXP` může být argumentem libovolný výraz a volání lze vnořovat;
  vyhodnocení zleva doprava (§5.1, p.10). Bez `FUNEXP` by to byly jen termy.
- S `PARAMLISTS` se argumenty vyhodnocují zleva doprava postupně od prvního
  seznamu k poslednímu, teprve pak se provede tělo (§5.10, p.17).

### Vestavěné funkce

Špatný počet nebo typ argumentu kterékoli z nich je chyba **5** (Spec §4, p.9).
Zástupný typ `Any` znamená hodnotu libovolného typu.

| Signatura | Pozn. |
|---|---|
| `print(value: Any): Unit` | `()` se vypíše jako `"()"` |
| `readLine(): String` | vrací i ukončovací LF |
| `readInt(): Int` | při EOF / rozsahu / chybném formátu vrací 0 |
| `readDouble(): Double` | obdobně |
| `readBoolean(): Boolean` | jen s `BOOLTHEN` (§5.2, p.10) |
| `toStr(value: Any): String` | Double s nenulovou des. částí formátem `%.2f` |
| `toInt(value: Double): Int` | osekne desetinnou část |
| `strLength(value: String): Int` | |
| `subStr(value: String, start: Int, end: Int): String` | mimo rozsah → běhová **40** |
| `ord(value: String, index: Int): Int` | mimo rozsah vrací -1 |
| `chr(code: Int): String` | mimo 0–127 → běhová chyba |

### Členové hodnot (VALMEM)

Podporovány jsou **právě** tito čtyři členové, zapisované bez prázdného seznamu
argumentů, řetězení povoleno (`number.floor.toInt`) — Spec §5.4, p.12:

| Příjemce | Člen | Typ výsledku |
|---|---|---|
| libovolná hodnota | `toString` | `String` |
| `Double` | `toInt` | `Int` |
| `Double` | `floor` | `Double` |
| `String` | `length` | `Int` |

`N_MEMBER` tedy nejdřív zkusí tuhle čtyřku, pak
`func_table_lookup_method` pro statický typ příjemce (EXTKW), jinak chyba **5**.

## 6. Výrazy

Jediná implicitní konverze v jazyce je **rozšíření `Int` na `Double`**. Opačná
neexistuje — `Double` na místě očekávajícím `Int` je chyba **6** (Spec §1.3,
p.4). Při nesouladu typů operandů končí překlad chybou **6** (§3, p.8).

| Operátor | Pravidlo | Zdroj |
|---|---|---|
| `+` `-` `*` | `Int`×`Int` → `Int`; je-li jeden operand `Double`, druhý se konvertuje a výsledek je `Double` | §3, p.8 |
| `/` | `Int`×`Int` → celočíselné, zaokrouhlení **k nule**; s `Double` → IEEE 754 | §3, p.8 |
| `+` nad `String`×`String` | konkatenace | §3, p.8 |
| unární `-` | jen na číselnou hodnotu, typ nemění | §3, p.8 |
| `<` `<=` `>` `>=` | dvě číselné (s konverzí `Int`→`Double`) **nebo** dva `String` lexikograficky | §3, p.8 |
| `==` `!=` | hodnoty stejných typů nebo dvě číselné | §3, p.8 |
| `!` `&&` `\|\|` | operandy musí být `Boolean`; zkratové vyhodnocení zleva doprava | §5.2, p.10 |

- **Automatická konverze na řetězec je zakázána** — `"a" + 1` je chyba **6**, je
  nutné explicitně `toStr` (§3, p.8).
- Řetězení relačních operátorů není povoleno; řeší to precedenční tabulka
  (nulová asociativita, viz [`precedencni_tabulka.md`](precedencni_tabulka.md)),
  ne semantika.
- Unární `+` není nutné podporovat, nebude testováno (Spec p.8, pozn. 2).
- `Boolean` je bez `BOOLTHEN` jen interní typ výsledku relačních výrazů a nelze
  jej uložit, předat ani vrátit. S `BOOLTHEN` je to plnohodnotný typ včetně
  literálů `true` / `false` a porovnávání přes `==` / `!=` (§1.3 p.4, §5.2 p.10).
- `INTERPOLATEDS` nemá typové omezení na vložené hodnoty: *„Každá vložená
  hodnota se převádí stejným způsobem jako funkcí `toStr`"* (§5.6, p.14). Pozor,
  proto se `s"..."` **nesmí** v parseru rozložit na konkatenaci přes `+` — ta by
  na nestringovém operandu typově selhala.

## 7. Řídicí konstrukce

| Kontrola | Uzel / pole | Chyba | Zdroj |
|---|---|---|---|
| podmínka `if` / `while` není `Boolean` | `if_stmt.cond`, `while_stmt.cond` | **6** | §2.4, §2.5, p.7 |
| `if` jako výraz: typy větví nejsou shodné (příp. s konverzí) | `N_IF_EXPR` | **6** | §5.3, p.11 |
| mez nebo krok `for` není `Int` | `for_stmt.from/to/step` | **6** | §5.3, p.11 |
| stráž `for` není `Boolean` | `for_stmt.guards` | **6** | §5.3, p.11 |
| zápis do řídicí proměnné `for` | `N_ASSIGN` | **7** | §5.3, p.11 |
| nulový **literálový** krok rozsahu | `for_stmt.step` | **10** | §5.3 p.11, §6 p.18 |

- Bez `BOOLTHEN` musí být podmínka relační výraz; s `BOOLTHEN` smí být libovolný
  výraz typu `Boolean` a `else` přestává být povinné (§5.2, p.10).
- U `N_IF_EXPR` (CONTROL) je `else` naopak **povinný** a výsledkem je hodnota
  provedené větve (§5.3, p.11).
- Řídicí proměnná `for` je **nová nemodifikovatelná** proměnná typu `Int`,
  platná v těle cyklu. Meze i krok se vyhodnotí **právě jednou** před první
  iterací (§5.3, p.11).
- Nenulovost kroku kontroluje překladač **jen pro literály**; pro složitější
  výraz se generuje kód končící běhovou chybou **40** (§5.3, p.11).

## 8. Návratový typ a návratová hodnota

Nejhustší část specifikace (§2.3, p.6–7). Pravidla:

1. `return výraz` ihned ukončí funkci, i z vnořené větve či cyklu. **Samostatný
   `return`** vrací `()` a je povolen **pouze** ve funkci s explicitním
   návratovým typem `Unit` — jinak chyba **10**.
2. Bez `return` vrací funkce výsledek svého těla:
   - jednořádkové tělo → hodnota jeho výrazu či volání,
   - blok zakončený výrazem či voláním → hodnota tohoto posledního příkazu,
   - blok zakončený **definicí proměnné, přiřazením nebo cyklem** → `()` typu
     `Unit`.

   „Poslední příkaz bloku" je poslední příkaz zapsaný **přímo** v daném bloku,
   nikoli uvnitř jeho podbloků. Hodnoty z těla cyklu se do výsledku nadřazeného
   bloku nepřenášejí.
3. Není-li `if` výrazem, může jím tělo funkce končit jen pokud je návratový typ
   explicitně `Unit`, **nebo** všechny větve končí `return`, **nebo** návratový
   typ není uveden a výsledky všech větví jsou `Unit`. Končí-li větev dalším
   `if`, ověřuje se totéž rekurzivně. Chybějící `else` (BOOLTHEN) se chová jako
   větev s `()`.
4. Ve funkci s explicitním návratovým typem `Unit` se návratová hodnota běžně
   **vyhodnotí, ale zahodí** a funkce vrací `()` — platí to i pro `return`.
   Jinak musí být každá explicitně i implicitně vracená hodnota kompatibilní
   s návratovým typem.

Návratový typ **musí** být explicitně uveden v hlavičce, pokud dochází k přímé
či nepřímé rekurzi, **nebo** pokud se kdekoli v těle vyskytuje `return`. Jinak se
odvodí z výsledku těla podle pravidel výše.

Porušení kteréhokoli z nich je typová chyba **6**, a **kontroly platí i pro
nedosažitelný kód** (Spec p.7).

### Důsledek pro architekturu

Nepřímá rekurze znamená, že je potřeba detekce cyklů v odvozování, takže
analýza je nutně **dvouprůchodová**:

1. průchod posbírá signatury všech funkcí a rozšiřujících metod do `FuncTable`
   (funkce se smí volat před svou lexikální definicí),
2. průchod kontroluje těla a doplňuje `SymFunc.ret_type` u funkcí bez explicitní
   anotace.

Samostatný graf volání k tomu potřeba není: než se otevře rámec kontrolovaného
těla, projde se jednou celé a doplní se návratové typy funkcí, které se v něm
volají (`resolve_callees`). Díky tomu se žádné tělo nekontroluje vnořeně do
jiného — jinak by vnitřní tělo vidělo lokální proměnné toho vnějšího. Cyklus se
pozná podle příznaku `SymFunc.resolving` a je to chyba **6**, protože u přímé
i nepřímé rekurze je anotace povinná.

## 9. Rozhodnuté otázky

- **Kam s typem výrazu.** Rozhodnuto: `Node.type` vedle `kind` / `pos` /
  `next`, vyplňuje semantika u každého výrazového uzlu, codegen typy
  nepřepočítává. `ast_new` ho nastavuje na `TY_UNKNOWN`, aby nevyplněné pole
  nevypadalo jako `Int` (nula enumu je `TY_INT`).
- **Implicitní konverze jako explicitní uzel.** Dodrženo: rozšíření
  `Int`→`Double` vkládá semantika jako `N_CAST`, codegen o implicitních
  konverzích neví. Seznam míst, kde se vkládá, je v `semantic.h`.
- **Pop scopu vs. tombstony.** `scope_stack_pop` zahazuje celou tabulku scopu
  (`ht_free`), ne po klíčích.
- **Vlastnictví tabulek.** Scope stack vytváří a uvolňuje `main.c`, tabulku
  funkcí semantika sama — zapsáno nad vstupním bodem v `semantic.h`.
- **`@main` bez závorek.** `@main def m: Unit` (bezparametrický zápis
  z PARAMLISTS) povolen: podmínka „nesmí mít žádný parametr" (§2, p.4) je
  splněná. Specifikace tuhle kombinaci neřeší; kdyby ji fórum rozhodlo jinak,
  je to jedna podmínka v `collect_main`.
- **Pořadí `return` vs. kódy.** Samostatný `return` mimo funkci s explicitním
  `Unit` je **10**, `return` s hodnotou ve funkci bez anotace **6**,
  nekompatibilní typ hodnoty **6**.
- **Boolean bez BOOLTHEN.** Celé omezení „nelze uložit, předat ani vrátit" je
  jediný predikát `sem_is_value_type`; přepíná se `-DSEM_HAVE_BOOLTHEN=0`.

## 10. Testovací matice

Na každý řádek tabulek v sekcích 3–8 jeden minimální vstupní program
a očekávaný návratový kód. Odhalí přesně ty záměny 6/7 a 4/3, které se jinak
hledají v debuggeru.

Hotové jsou v `tests/`, parser ještě není, takže každý „program" je AST
složený ručně pomocníky z `semantic_test_util.h`:

| Soubor | Co pokrývá |
|---|---|
| `semantic_decl_test.cpp` | sekce 3, redefinice (`@main`, signatury, parametry) |
| `semantic_stmt_test.cpp` | sekce 4 a 7 (proměnné, přiřazení, `if`/`while`/`for`) |
| `semantic_type_test.cpp` | sekce 5, 6 a 8 (výrazy, volání, konverze, návraty) |
