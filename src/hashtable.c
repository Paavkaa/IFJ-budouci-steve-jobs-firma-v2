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
    void* value; /* vlastneny, pokud je free_value != NULL */
    SlotState state;
} Slot;

struct Hashtable
{
    Slot* slots; /* vlastni alokace: pri rustu se vymeni jen toto pole */
    size_t capacity;
    size_t count; /* zive polozky (SLOT_OCCUPIED) */
    size_t tombstones; /* nahrobky (SLOT_TOMBSTONE) */
    HtValueFree free_value; /* smi byt NULL */
};

/*
Kapacity tabulky. Kazda je prvni prvocislo vetsi nez dvojnasobek te
predchozi. Prvocislo nam nezarucuje uplnost sondy, protoze linearni
sondovani s krokem 1 projde vsechny sloty pri libovolne kapacite. Jde o to,
ze hash % capacity s prvocislem bere v uvahu cele 32bitove slovo. Pri
mocnine dvojky by zbyly jen spodni bity. FNV-1a ma slusnou lavinu, takze je
to pojistka, ktera nic nestoji.

Posledni prvek je strop, na ktery program v IFJ26 v praxi nedosahne.
*/
static const size_t ht_primes[] = {
    13, 29, 59, 127, 257, 521, 1049, 2099,
    4201, 8419, 16843, 33703, 67409
};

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
