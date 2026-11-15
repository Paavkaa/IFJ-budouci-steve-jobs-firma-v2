# Pravidla redukce pro výrazy IFJ26

Precedenční tabulka (`precedencni_tabulka.md`) rozhoduje, **kdy** se redukuje.
Tato pravidla rozhodují, **na co**: ve větvi `>` algoritmu z přednášky VIII
(s. 5) se hledá pravidlo, jehož pravá strana odpovídá handle mezi značkou `<`
a vrcholem zásobníku. Pokud žádné neodpovídá, končí překlad chybou 2 — to je
druhé chybové místo algoritmu, nezávislé na prázdných buňkách tabulky.

Tvar gramatiky odpovídá výkladu z přednášky VIII (s. 8), kde
`P = { E → (E), E → id, E → E op E }` s jedním pravidlem na každý operátor.

## Značení

- `E` je jediný neterminál gramatiky
- `i` je operand: `TOKEN_ID`, `TOKEN_INT_LIT`, `TOKEN_DOUBLE_LIT`
  nebo `TOKEN_STRING_LIT`; syntaxe mezi nimi nerozlišuje, druh uzlu AST se
  určí z tokenu
- `-u` a `-` jsou **dva různé terminály**, i když oba vznikají z
  `TOKEN_MINUS`; o druh rozhoduje předchozí token výrazu (viz #14)

## Pravidla

```
 1:  E -> i
 2:  E -> ( E )
 3:  E -> E * E
 4:  E -> E / E
 5:  E -> E + E
 6:  E -> E - E
 7:  E -> E < E
 8:  E -> E <= E
 9:  E -> E > E
10:  E -> E >= E
11:  E -> E == E
12:  E -> E != E
13:  E -> -u E
```

Žádná dvě pravidla nemají stejnou pravou stranu: pravé strany se liší buď
délkou (1, 2 nebo 3 symboly), nebo terminálem operátoru. Jediná dvojice, kde
by ke kolizi mohlo dojít, je unární a binární mínus, a ta je oddělená
rozdílnými terminály `-u` a `-`.

Gramatika je nejednoznačná, například `a + b + c` lze odvodit dvěma způsoby.
To je záměr: nejednoznačnost řeší precedenční tabulka, nikoli gramatika,
stejně jako v `Gexpr` z přednášky.

## Co pravidlo nemá

- **prázdné závorky `()`** — buňka `[(, )]` je `=`, takže se `)` nashiftuje a
  vznikne handle `( )`, kterému neodpovídá žádné pravidlo
- **unární plus** — v tabulce je `+u` zastoupen, ale Specifikace §4 (pozn. 2,
  s. 8) unární plus nepodporuje, takže handle `+u E` je neredukovatelný

Oba případy tedy končí chybou 2 na chybějícím pravidle, nikoli na prázdné
buňce. Totéž platí pro nedokončený výraz `a +`, kde vznikne handle `E +`.

## Trasování

Značka `<` se podle přednášky VIII (s. 5) vkládá za nejvyšší **terminál** na
zásobníku, nikoli před shiftovaný symbol. Proto se do handle dostane i
neterminál, který nad tím terminálem leží.

### `-7 / 2`

| zásobník | vstup | buňka | akce |
|---|---|---|---|
| `$` | `-u 7 / 2 $` | `[$, -u]` = `<` | shift se značkou |
| `$ < -u` | `7 / 2 $` | `[-u, i]` = `<` | shift se značkou |
| `$ < -u < i` | `/ 2 $` | `[i, /]` = `>` | handle `i`, pravidlo 1 |
| `$ < -u E` | `/ 2 $` | `[-u, /]` = `>` | handle `-u E`, pravidlo 13 |
| `$ E` | `/ 2 $` | `[$, /]` = `<` | shift se značkou |
| `$ < E /` | `2 $` | `[/, i]` = `<` | shift se značkou |
| `$ < E / < i` | `$` | `[i, $]` = `>` | handle `i`, pravidlo 1 |
| `$ < E / E` | `$` | `[/, $]` = `>` | handle `E / E`, pravidlo 4 |
| `$ E` | `$` | — | `b = $` a `top = $`, přijato |

Unární mínus se redukuje dříve, než se `/` dostane na zásobník, takže výraz
znamená `(-7) / 2`. Rozhoduje o tom buňka `[-u, /]`.

### `a - -b`

| zásobník | vstup | buňka | akce |
|---|---|---|---|
| `$` | `a - -u b $` | `[$, i]` = `<` | shift se značkou |
| `$ < i` | `- -u b $` | `[i, -]` = `>` | handle `i`, pravidlo 1 |
| `$ E` | `- -u b $` | `[$, -]` = `<` | shift se značkou |
| `$ < E -` | `-u b $` | `[-, -u]` = `<` | shift se značkou |
| `$ < E - < -u` | `b $` | `[-u, i]` = `<` | shift se značkou |
| `$ < E - < -u < i` | `$` | `[i, $]` = `>` | handle `i`, pravidlo 1 |
| `$ < E - < -u E` | `$` | `[-u, $]` = `>` | handle `-u E`, pravidlo 13 |
| `$ < E - E` | `$` | `[-, $]` = `>` | handle `E - E`, pravidlo 6 |
| `$ E` | `$` | — | `b = $` a `top = $`, přijato |

Oba mínusy pocházejí ze stejného tokenu. Kdyby druhý z nich byl klasifikován
jako binární, sáhlo by se na buňku `[-, -]`, která je `>`, a redukoval by se
handle `E -`, jemuž neodpovídá žádné pravidlo.

## Dopad rozšíření

- FUNEXP (#73) přidává pravidlo pro volání funkce jako operand; na rozdíl od
  druhů operandu v pravidle 1 jde o jinou syntaktickou konstrukci, takže
  vlastní pravidlo potřebuje.
- BOOLTHEN (#76) přidává pravidla pro nové operátory, jedno na každý, a mění
  tím i počet hladin priorit v tabulce.
