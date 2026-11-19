# Precedenční tabulka pro výrazy IFJ26

Řádek je terminál nejblíže vrcholu zásobníku, sloupec je aktuální token na vstupu.

|        | +u | -u | * | / | + | - | < | <= | > | >= | == | != | ( | ) | i | $ |
|--------|----|----|---|---|---|---|---|----|---|----|----|----|---|---|---|---|
| **+u** | <  | <  | > | > | > | > | > | >  | > | >  | >  | >  | < | > | < | > | 
| **-u** | <  | <  | > | > | > | > | > | >  | > | >  | >  | >  | < | > | < | > |  
| *****  | <  | <  | > | > | > | > | > | >  | > | >  | >  | >  | < | > | < | > |  
| **/**  | <  | <  | > | > | > | > | > | >  | > | >  | >  | >  | < | > | < | > |  
| **+**  | <  | <  | < | < | > | > | > | >  | > | >  | >  | >  | < | > | < | > |  
| **-**  | <  | <  | < | < | > | > | > | >  | > | >  | >  | >  | < | > | < | > |  
| **<**  | <  | <  | < | < | < | < | - | -  | - | -  | >  | >  | < | > | < | > |  
| **<=** | <  | <  | < | < | < | < | - | -  | - | -  | >  | >  | < | > | < | > |  
| **>**  | <  | <  | < | < | < | < | - | -  | - | -  | >  | >  | < | > | < | > |  
| **>=** | <  | <  | < | < | < | < | - | -  | - | -  | >  | >  | < | > | < | > |  
| **==** | <  | <  | < | < | < | < | < | <  | < | <  | -  | -  | < | > | < | > |  
| **!=** | <  | <  | < | < | < | < | < | <  | < | <  | -  | -  | < | > | < | > |  
| **(**  | <  | <  | < | < | < | < | < | <  | < | <  | <  | <  | < | = | < | - |  
| **)**  | -  | -  | > | > | > | > | > | >  | > | >  | >  | >  | - | > | - | > |  
| **i**  | -  | -  | > | > | > | > | > | >  | > | >  | >  | >  | - | > | - | > |  
| **$**  | <  | <  | < | < | < | < | < | <  | < | <  | <  | <  | < | - | < | - |  


## Legenda

- `<` zahájení handle, `>` redukce, `=` shift bez značky
- `-` prázdná buňka, tedy chyba; návratové kódy níže
- přijetí výrazu není buňkou tabulky, řeší ho podmínka ukončení cyklu (R3)
- `+u` a `-u` jsou unární operátory, `+` a `-` binární; o druh rozhoduje předchozí
  token výrazu (viz #14), lexer je nerozlišuje
- `i` je operand, tedy identifikátor proměnné nebo literál

## Zdroje

- priority a asociativita operátorů: Specifikace, §3, s. 7
- pravidla konstrukce tabulky: IFJ, přednáška VIII, s. 8-12
- návratové kódy: Specifikace, §6, s. 18
- pravidla redukce, podle kterých se redukují handle: `pravidla_redukce.md`

## Chybové buňky a jejich návratové kódy

Prázdných buněk je 31 v sedmi skupinách:

| Skupina | Buněk | Dvojice | Příklad |
|---|---|---|---|
| A | 20 | relační × relační v rámci jedné hladiny priorit | `a < b <= c` |
| B | 2 | `)` nebo `i` × `(` | `a(` |
| C | 2 | `)` nebo `i` × `i` | `a b` |
| D | 4 | `)` nebo `i` × unární `+` nebo `-` | nedosažitelné |
| E | 1 | `(` × `$` | `(a + b` a konec výrazu |
| F | 1 | `$` × `)` | `a + b)` |
| G | 1 | `$` × `$` | prázdný výraz |

### R1 — všechny prázdné buňky vracejí 2

Specifikace §6 (s. 18) definuje 6 jako sémantickou chybu typové kompatibility
a odvození typu, kterou lze rozhodnout až nad hotovým výrazem. Buňka
precedenční tabulky rozhoduje pouze o tom, zda dvojice symbolů smí následovat
po sobě, což spadá do kategorie 2 („chybná syntaxe, nepovolená konstrukce").
Žádná buňka tabulky proto nemůže znamenat 6 a dělení kódů 2 vs 6 uvnitř
tabulky nedává smysl.

### R2 — skupina D jde stejnou chybovou cestou

Při správné klasifikaci unárního a binárního mínusu (#14) jsou tyto čtyři
buňky nedosažitelné, protože po operandu i po `)` je mínus vždy binární.
Kód je přesto neodlišuje a vrací 2. Kód 99 je podle Specifikace §6 vyhrazen
chybě neovlivněné vstupním programem, což by zde platilo jen za předpokladu
bezchybné klasifikace; takový předpoklad se do chybové cesty nezadrátovává.

### R3 — ukončení řeší cyklus, ne buňka

Buňka `[$, $]` je prázdná, tedy chybová (skupina G), a přijetí výrazu se řídí
podmínkou ukončení cyklu `until b = $ and top = $` z přednášky VIII (s. 5),
kde `top` je terminál nejblíže vrcholu zásobníku. Protože se podmínka testuje
až po provedení těla cyklu, vyplyne z toho i chování ve dvou mezních
případech:

- prázdný výraz, tedy volání analýzy tam, kde žádný výraz není: první iterace
  sáhne na `[$, $]`, narazí na prázdnou buňku a skončí chybou 2,
- nedokončený výraz na konci logického řádku: `a +` skončí na prázdné buňce
  pro operátor proti `$`, `(a + b` na buňce `[(, $]`.

Kontrola, že na zásobníku stojí právě jedno `E`, je proto obranná pojistka,
nikoli nosná podmínka: dva operandy vedle sebe blokuje buňka `[i, i]`
a nedoredukovaný handle znamená, že `top` není `$`.

## Odchylky od výkladu v přednášce

- Přednáška VIII (s. 9) zná jen levou a pravou asociativitu. Hladiny 4 a 5
  jsou podle Specifikace bez asociativity, což je zde zapsáno prázdnou buňkou.

## Dopad rozšíření

- FUNEXP (#73) mění skupinu B z chyby na relaci, protože volání funkce se
  stává operandem.
- BOOLTHEN (#76) přidává operátory a tím i nové hladiny priorit.
