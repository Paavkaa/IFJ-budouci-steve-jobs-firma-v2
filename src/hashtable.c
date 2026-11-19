/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

#include "hashtable.h"

#include <stdlib.h>
#include <string.h>

/*
Stav slotu. SLOT_EMPTY je schvalne nula: tabulka alokovana pres calloc je
tak hned korektne prazdna a po alokaci se nemusi nic prochazet.
*/
typedef enum SlotState
{
    SLOT_EMPTY = 0,
    SLOT_OCCUPIED,
    SLOT_TOMBSTONE
} SlotState;

typedef struct Slot
{
    const char* key; /* nevlastneny, tabulka ho nekopiruje ani neuvolnuje */
    void* value;     /* vlastneny, pokud je free_value != NULL */
    SlotState state;
} Slot;

struct Hashtable
{
    Slot* slots; /* vlastni alokace: pri rustu se vymeni jen toto pole */
    size_t capacity;
    size_t count;           /* zive polozky (SLOT_OCCUPIED) */
    size_t tombstones;      /* nahrobky (SLOT_TOMBSTONE) */
    HtValueFree free_value; /* smi byt NULL */
};

/*
Maximalni load faktor 0.7, drzeny jako zlomek, aby se prah pocital
celociselne a nezatahoval float do prekladace.
*/
#define HT_LOAD_NUM 7
#define HT_LOAD_DEN 10

/*
Kapacity tabulky. Kazda je prvni prvocislo vetsi nez dvojnasobek te
predchozi. Prvocislo nam nezarucuje uplnost sondy, protoze linearni
sondovani s krokem 1 projde vsechny sloty pri libovolne kapacite. Jde o to,
ze hash % capacity s prvocislem bere v uvahu cele 32bitove slovo. Pri
mocnine dvojky by zbyly jen spodni bity. FNV-1a ma slusnou lavinu, takze je
to pojistka, ktera nic nestoji.

Posledni prvek je strop, na ktery program v IFJ26 v praxi nedosahne.
*/
static const size_t ht_primes[] = {13,   29,   59,   127,   257,   521,  1049,
                                   2099, 4201, 8419, 16843, 33703, 67409};

#define HT_PRIME_COUNT (sizeof ht_primes / sizeof ht_primes[0])

/*
Najde prvni kapacitu z tabulky, ktera je vetsi nez `capacity`. Za stropem
vrati 0 a ht_insert to prevede na HT_ERR_INTERNAL. Assert jsem nepouzil,
protoze s NDEBUG zmizi a pak by nic nezabranilo tomu, aby se nula dal
pouzivala jako delitel.
*/
static size_t next_prime(size_t capacity)
{
    for (size_t i = 0; i < HT_PRIME_COUNT; i++)
    {
        if (ht_primes[i] > capacity)
        {
            return ht_primes[i];
        }
    }
    return 0;
}

#define HT_NO_INDEX SIZE_MAX

/*
Jak sonda skoncila.

PROBE_FOUND      index ukazuje na slot, ve kterem klic lezi
PROBE_EMPTY      klic v tabulce neni, index je prazdny slot, na kterem se
                 sonda zastavila
PROBE_EXHAUSTED  klic v tabulce neni a sonda prosla vsech capacity slotu,
                 index je HT_NO_INDEX
*/
typedef enum ProbeEnd
{
    PROBE_FOUND,
    PROBE_EMPTY,
    PROBE_EXHAUSTED
} ProbeEnd;

typedef struct Probe
{
    ProbeEnd end;
    size_t index;
    /* prvni nahrobek, ktery sonda minula, jinak HT_NO_INDEX */
    size_t first_tombstone;
} Probe;

/*
Jedina sondovaci smycka, kterou vola hledani, vkladani i mazani. Vraci
indexy, ne ukazatele, takze staci const Hashtable*. Volajici s nekonstantni
tabulkou pak sahne indexem do sveho pole.

Sonda se zastavi jen na prazdnem slotu nebo na nalezenem klici. Nahrobek
preskoci vzdy. strcmp se vola jen u SLOT_OCCUPIED, protoze key u prazdneho
slotu nebo nahrobku nesmime cist.
*/
static Probe ht_probe(const Hashtable* table, const char* key)
{
    Probe probe = {PROBE_EXHAUSTED, HT_NO_INDEX, HT_NO_INDEX};
    size_t i = ht_hash(key) % table->capacity;

    for (size_t n = 0; n < table->capacity; n++)
    {
        const Slot* slot = &table->slots[i];

        switch (slot->state)
        {
        case SLOT_EMPTY:
            probe.end = PROBE_EMPTY;
            probe.index = i;
            return probe;

        case SLOT_TOMBSTONE:
            if (probe.first_tombstone == HT_NO_INDEX)
            {
                probe.first_tombstone = i;
            }
            break;

        case SLOT_OCCUPIED:
            if (strcmp(slot->key, key) == 0)
            {
                probe.end = PROBE_FOUND;
                probe.index = i;
                return probe;
            }
            break;
        }

        if (++i == table->capacity)
        {
            i = 0;
        }
    }

    return probe;
}

/*
Vlozi klic a hodnotu do cerstveho pole, kde jsou jen prazdne sloty. Bez
kontroly duplicit, prahu i nahrobku: klice pochazeji z predchozi tabulky,
takze uz jsou unikatni. Nesmi to delat ht_insert, protoze ta by znovu
kontrolovala prah a rekurzivne rostla uprostred rustu.

Smycka skonci vzdy: ht_rehash ji vola jen s kapacitou vetsi nez count,
takze aspon jeden prazdny slot existuje.
*/
static void ht_insert_fresh(Slot* slots, size_t capacity, const char* key,
                            void* value)
{
    size_t i = ht_hash(key) % capacity;

    while (slots[i].state != SLOT_EMPTY)
    {
        if (++i == capacity)
        {
            i = 0;
        }
    }

    slots[i].key = key;
    slots[i].value = value;
    slots[i].state = SLOT_OCCUPIED;
}

/*
Presune zive polozky do noveho pole o `new_capacity` slotech. Stejna funkce
slouzi k rustu (vetsi kapacita) i k vycisteni nahrobku (stejna kapacita).

Nove pole se alokuje drive, nez se uvolni stare. Kdyz calloc selze, vrati
se false a tabulka zustane presne v puvodnim stavu.

Kopiruji se jen sloty. Ulozeny void* se prenasi jako ukazatel, takze data,
na ktera ukazuje, zustavaji na svem miste.
*/
static bool ht_rehash(Hashtable* table, size_t new_capacity)
{
    Slot* new_slots = calloc(new_capacity, sizeof *new_slots);
    if (new_slots == NULL)
    {
        return false;
    }

    for (size_t i = 0; i < table->capacity; i++)
    {
        const Slot* old = &table->slots[i];
        if (old->state == SLOT_OCCUPIED)
        {
            ht_insert_fresh(new_slots, new_capacity, old->key, old->value);
        }
    }

    free(table->slots);
    table->slots = new_slots;
    table->capacity = new_capacity;
    table->tombstones = 0;
    /* count se nemeni: presunuly se vsechny zive polozky a nic jineho. */

    return true;
}

Hashtable* ht_new(HtValueFree free_value)
{
    Hashtable* table = malloc(sizeof *table);
    if (table == NULL)
    {
        return NULL;
    }

    table->slots = calloc(ht_primes[0], sizeof *table->slots);
    if (table->slots == NULL)
    {
        free(table);
        return NULL;
    }

    table->capacity = ht_primes[0];
    table->count = 0;
    table->tombstones = 0;
    table->free_value = free_value;
    return table;
}

void ht_free(Hashtable* table)
{
    if (table == NULL)
    {
        return;
    }

    if (table->free_value != NULL)
    {
        for (size_t i = 0; i < table->capacity; i++)
        {
            if (table->slots[i].state == SLOT_OCCUPIED)
            {
                table->free_value(table->slots[i].value);
            }
        }
    }

    free(table->slots);
    free(table);
}

/* Prekrocilo by `used` obsazenych slotu prah pri kapacite `capacity`? */
static bool over_load_factor(size_t used, size_t capacity)
{
    return used * HT_LOAD_DEN > capacity * HT_LOAD_NUM;
}

HtResult ht_insert(Hashtable* table, const char* key, void* value)
{
    Probe probe = ht_probe(table, key);

    /* Duplicita: ulozena hodnota zustava, `value` dal vlastni volajici
       a tabulka ji neuvolnuje. Odmitnute vkladani tabulku nezvetsuje,
       proto se tohle testuje pred prahem. */
    if (probe.end == PROBE_FOUND)
    {
        return HT_DUPLICATE;
    }

    /* Do prahu se zapocitavaji i nahrobky, protoze sondu prodluzuji
       stejne jako zive polozky. */
    if (over_load_factor(table->count + table->tombstones + 1, table->capacity))
    {
        size_t new_capacity = table->capacity;

        /* Kdyz prah prekracuji uz samotne zive polozky, je potreba rust.
           Jinak ho prekracuji nahrobky a staci prerovnat na stejne
           kapacite. */
        if (over_load_factor(table->count + 1, table->capacity))
        {
            new_capacity = next_prime(table->capacity);
            if (new_capacity == 0)
            {
                return HT_ERR_INTERNAL; /* strop tabulky prvocisel */
            }
        }

        if (!ht_rehash(table, new_capacity))
        {
            return HT_ERR_INTERNAL; /* tabulka zustala beze zmeny */
        }

        /* Po prerovnani jsou indexy z prvni sondy neplatne. */
        probe = ht_probe(table, key);
    }

    /* Pri dodrzenem load faktoru nedosazitelne. Kdyz k tomu dojde,
       je porusena invarianta tabulky. */
    if (probe.end == PROBE_EXHAUSTED)
    {
        return HT_ERR_INTERNAL;
    }

    /* PROBE_EMPTY: sonda dosla na prazdny slot, takze klic v retezci
       urcite neni. Teprve ted je bezpecne recyklovat prvni nahrobek,
       ktery sonda minula. Kdybychom do nej zapsali hned, jak jsme ho
       videli, mohl by tentyz klic lezet dal v retezci a ulozil by se
       podruhe. */
    Slot* slot;
    if (probe.first_tombstone != HT_NO_INDEX)
    {
        slot = &table->slots[probe.first_tombstone];
        table->tombstones--;
    }
    else
    {
        slot = &table->slots[probe.index];
    }

    slot->key = key;
    slot->value = value;
    slot->state = SLOT_OCCUPIED;
    table->count++;

    return HT_OK;
}

void* ht_lookup(const Hashtable* table, const char* key)
{
    Probe probe = ht_probe(table, key);

    if (probe.end != PROBE_FOUND)
    {
        return NULL;
    }
    return table->slots[probe.index].value;
}

bool ht_delete(Hashtable* table, const char* key)
{
    Probe probe = ht_probe(table, key);

    /* Klic chybi: tabulka ani citace se nemeni. */
    if (probe.end != PROBE_FOUND)
    {
        return false;
    }

    Slot* slot = &table->slots[probe.index];

    if (table->free_value != NULL)
    {
        table->free_value(slot->value);
    }

    /* Vzdy nahrobek, nikdy SLOT_EMPTY. Prazdny slot zastavuje sondu,
       takze uprostred retezce by se klice za nim staly nedosazitelnymi. */
    slot->state = SLOT_TOMBSTONE;

    /* Sonda key ani value u nahrobku necte. Vynulovanim jen zajistime,
       ze pripadny budouci kod spadne na NULL, misto aby pouzil uvolnenou
       pamet. value se nuluje az po free_value. */
    slot->key = NULL;
    slot->value = NULL;

    table->count--;
    table->tombstones++;

    return true;
}

size_t ht_count(const Hashtable* table)
{
    return table->count;
}

size_t ht_capacity(const Hashtable* table)
{
    return table->capacity;
}

/*
FNV-1a, 32 bit: offset basis 2166136261, prvocislo 16777619. Zvolena kvuli
tomu, jake klice tabulka dostava - identifikatory, tedy kratke retezce. Na
bajt pripada jeden XOR a jedno nasobeni, nepotrebuje zadne tabulky ani stav
mezi volanimi. XOR pred nasobenim ji odlisuje od FNV-1 a dava lepsi rozptyl
prave na kratkych klicich.

Bajty se ctou jako unsigned char, aby se u hodnot nad 0x7F nerozsirilo
znamenko - retezcove literaly mohou nest UTF-8. Preteceni pri nasobeni je
u uint32_t definovane zabaleni, ne nedefinovane chovani.

Vraci hash pred redukci modulo kapacitu; tu dela volajici (viz hashtable.h).
*/
uint32_t ht_hash(const char* key)
{
    uint32_t hash = 2166136261u;

    for (const unsigned char* p = (const unsigned char*)key; *p != '\0'; p++)
    {
        hash ^= (uint32_t)*p;
        hash *= 16777619u;
    }

    return hash;
}

bool ht_next(const Hashtable* table, size_t* cursor, const char** key,
             void** value)
{
    for (size_t i = *cursor; i < table->capacity; i++)
    {
        const Slot* slot = &table->slots[i];

        if (slot->state == SLOT_OCCUPIED)
        {
            if (key != NULL)
            {
                *key = slot->key;
            }
            if (value != NULL)
            {
                *value = slot->value;
            }
            *cursor = i + 1;
            return true;
        }
    }

    /* Konec: kurzor zustane na capacity, takze dalsi volani hned
     * vrati false a pole se znovu neprochazi. */
    *cursor = table->capacity;
    return false;
}