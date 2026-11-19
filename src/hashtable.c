/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

#include "hashtable.h"

#include <stdlib.h>
#include <string.h>

/**
 * @file
 * @brief Open-addressing hash table - the implementation of the ADT declared
 *        in hashtable.h.
 *
 * FNV-1a 32-bit hash, linear probing with step 1, prime capacities taken
 * from a static table, and an empty / occupied / tombstone state per slot.
 * ht_probe holds the one probing loop every operation runs on, ht_rehash is
 * the single growth path, and over_load_factor is the 0.7 rule counting
 * tombstones in: a tombstone still has to be crossed by a probe looking for
 * a key stored behind it, so a table full of them would turn lookups into a
 * linear walk unless the threshold weighed them like live entries. For the
 * same reason ht_delete marks a slot deleted instead of clearing it - an
 * empty slot stops a probe and would leave the keys further along the same
 * collision chain unreachable.
 *
 * @see hashtable.h for the interface contract the callers rely on
 */

/**
 * @brief Per-slot state, the field that decides how ht_probe treats a slot.
 *
 * SLOT_EMPTY is deliberately zero, so a calloc'd slot array is correctly
 * empty already and nothing has to be walked after allocation.
 */
typedef enum SlotState
{
    SLOT_EMPTY = 0,
    SLOT_OCCUPIED,
    SLOT_TOMBSTONE
} SlotState;

/** @brief One slot of the array: the pair plus the state ht_probe reads. */
typedef struct Slot
{
    const char* key; /**< not owned, the table neither copies nor frees it */
    void* value;     /**< owned if free_value != NULL */
    SlotState state;
} Slot;

/**
 * @brief The concrete type behind the opaque Hashtable handle of
 *        hashtable.h.
 */
struct Hashtable
{
    /** own allocation: growth swaps out just this array */
    Slot* slots;
    size_t capacity;
    size_t count;           /**< live entries (SLOT_OCCUPIED) */
    size_t tombstones;      /**< deleted slots (SLOT_TOMBSTONE) */
    HtValueFree free_value; /**< may be NULL */
};

/**
 * @brief Max load factor 0.7, kept as a fraction so the threshold stays
 *        integer arithmetic and no float enters the translator.
 *
 * Numerator; the denominator is HT_LOAD_DEN, the test itself is
 * over_load_factor.
 */
#define HT_LOAD_NUM 7
/** @brief Denominator paired with HT_LOAD_NUM. */
#define HT_LOAD_DEN 10

/**
 * @brief Table capacities. Each is the first prime above twice the previous
 *        one.
 *
 * A prime does not make the probe complete - linear probing with step 1
 * walks every slot at any capacity. The point is that hash % capacity with
 * a prime takes the whole 32-bit word into account, where a power of two
 * would leave only the low bits. FNV-1a avalanches decently, so this is
 * insurance that costs nothing.
 * The last entry is a ceiling an IFJ26 program will not reach in practice.
 */
static const size_t ht_primes[] = {13,   29,   59,   127,   257,   521,  1049,
                                   2099, 4201, 8419, 16843, 33703, 67409};

/** @brief Number of entries in ht_primes. */
#define HT_PRIME_COUNT (sizeof ht_primes / sizeof ht_primes[0])

/**
 * @brief First capacity in the table above `capacity`.
 *
 * @param capacity capacity to grow from
 * @retval 0    past the ceiling, which ht_insert turns into HT_ERR_INTERNAL
 * @retval >0   the next prime capacity
 *
 * Deliberately not an assert: with NDEBUG it would vanish and nothing would
 * then stop the zero from being used as a divisor.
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

/** @brief "no slot" marker for the indexes of Probe. */
#define HT_NO_INDEX SIZE_MAX

/**
 * @brief How a probe ended, the end field of Probe.
 */
typedef enum ProbeEnd
{
    /** index is the slot the key sits in */
    PROBE_FOUND,
    /** key absent, index is the empty slot the probe stopped on */
    PROBE_EMPTY,
    /** key absent and all capacity slots were walked, index is HT_NO_INDEX */
    PROBE_EXHAUSTED
} ProbeEnd;

/** @brief Outcome of one ht_probe run: why it stopped and where. */
typedef struct Probe
{
    ProbeEnd end;
    size_t index;
    /** first tombstone the probe passed, else HT_NO_INDEX */
    size_t first_tombstone;
} Probe;

/**
 * @brief The one probing loop, shared by lookup, insert and delete.
 *
 * Linear probing with step 1 from ht_hash(key) % capacity. The probe stops
 * only on an empty slot or on the key itself, a tombstone is always skipped.
 * Returns indexes rather than pointers, so a const Hashtable* is enough and
 * a caller holding a non-const table reaches into its own array by index.
 * strcmp runs for SLOT_OCCUPIED only - key must not be read on an empty slot
 * or a tombstone.
 *
 * @param table table to probe
 * @param key   identifier name to look for
 * @return how the walk ended, where it stopped, and the first tombstone it
 *         passed (ProbeEnd, Probe). Never more than capacity slots are
 *         walked: a table with no empty slot left reports PROBE_EXHAUSTED
 *         with index HT_NO_INDEX instead of looping forever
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

/**
 * @brief Puts key and value into a fresh array that holds nothing but empty
 *        slots.
 *
 * No duplicate, threshold or tombstone handling: the keys come from the
 * previous table, so they are unique already. ht_insert must not do this
 * job, it would re-check the threshold and grow recursively mid-growth.
 * The loop always ends: ht_rehash only calls it with a capacity above
 * count, so at least one empty slot exists.
 *
 * @param slots    fresh array, every slot SLOT_EMPTY
 * @param capacity slots in slots
 * @param key      key to store, not copied
 * @param value    value to store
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

/**
 * @brief Moves the live entries into a new array of `new_capacity` slots.
 *
 * The same function serves growth (bigger capacity) and clearing out the
 * tombstones (same capacity). The new array is allocated before the old one
 * is freed, so a failed calloc returns false and leaves the table exactly as
 * it was. Only slots are copied. A stored void* travels as a pointer, so
 * the data it points at stays where it is.
 *
 * @param table        table to rebuild
 * @param new_capacity slots in the new array, equal to the current capacity
 *                     when only tombstones are being cleared
 * @retval true  the array was swapped, tombstones are gone and count is
 *               unchanged - every live entry moved and nothing else did
 * @retval false allocation failed, the table is left exactly as it was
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
    /** count is unchanged: every live entry moved and nothing else did. */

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

/**
 * @brief Is `used` slots at capacity `capacity` already past the threshold?
 *
 * Integer test for a load factor above HT_LOAD_NUM / HT_LOAD_DEN, written
 * with multiplies so no division rounds and no float is involved.
 *
 * @param used     slots counted in, live entries plus tombstones wherever
 *                 the caller weighs tombstones as load
 * @param capacity slots in the table
 * @return true if the load factor is above the threshold
 */
static bool over_load_factor(size_t used, size_t capacity)
{
    return used * HT_LOAD_DEN > capacity * HT_LOAD_NUM;
}

HtResult ht_insert(Hashtable* table, const char* key, void* value)
{
    Probe probe = ht_probe(table, key);

    /** Duplicate: the stored value stays, `value` is still the caller's and
     * the table does not free it. A refused insert does not make the table
     * any bigger, which is why this comes before the threshold. */
    if (probe.end == PROBE_FOUND)
    {
        return HT_DUPLICATE;
    }

    /** Tombstones count towards the threshold too, they lengthen a probe
     * just as live entries do. */
    if (over_load_factor(table->count + table->tombstones + 1, table->capacity))
    {
        size_t new_capacity = table->capacity;

        /** Past the threshold on live entries alone means real growth is
         * needed. Otherwise it is the tombstones doing it and a rehash at
         * the same capacity is enough. */
        if (over_load_factor(table->count + 1, table->capacity))
        {
            new_capacity = next_prime(table->capacity);
            if (new_capacity == 0)
            {
                return HT_ERR_INTERNAL; /**< ceiling of the prime table */
            }
        }

        if (!ht_rehash(table, new_capacity))
        {
            return HT_ERR_INTERNAL; /**< table left unchanged */
        }

        /** The indexes from the first probe are stale after a rehash. */
        probe = ht_probe(table, key);
    }

    /** Unreachable while the load factor holds; getting here means the
     * table's invariant is broken. */
    if (probe.end == PROBE_EXHAUSTED)
    {
        return HT_ERR_INTERNAL;
    }

    /** PROBE_EMPTY: the probe reached an empty slot, so the key is certainly
     * not in the chain. Only now is it safe to recycle the first tombstone
     * the probe passed. Writing into it the moment it was seen could store
     * the same key twice, since it might sit further along the chain. */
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

    /** Key absent: neither the table nor the counters change. */
    if (probe.end != PROBE_FOUND)
    {
        return false;
    }

    Slot* slot = &table->slots[probe.index];

    if (table->free_value != NULL)
    {
        table->free_value(slot->value);
    }

    /** Always a tombstone, never SLOT_EMPTY. An empty slot stops a probe, so
     * mid-chain it would make the keys behind it unreachable. */
    slot->state = SLOT_TOMBSTONE;

    /** A probe reads neither key nor value on a tombstone. Clearing them
     * just means future code would trip over NULL instead of using freed
     * memory. value is cleared only after free_value has run. */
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

/**
 * @brief The hash function of the table: FNV-1a, 32 bit.
 *
 * Offset basis 2166136261, prime 16777619. Chosen for the keys this table
 * gets - identifiers, so short strings. One XOR and one multiply per byte,
 * no tables and no state between calls. The XOR before the multiply is what
 * sets it apart from FNV-1 and spreads short keys better.
 * Bytes are read as unsigned char so that values above 0x7F do not
 * sign-extend - string literals may carry UTF-8. Overflow on the multiply
 * is defined wraparound for uint32_t, not undefined behaviour.
 *
 * @param key identifier name to hash
 * @return the hash before the reduction modulo the capacity; that is the
 *         caller's job (see hashtable.h)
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

    /** Done. The cursor parks on capacity, so the next call returns false
     * right away instead of walking the array a second time. */
    *cursor = table->capacity;
    return false;
}
