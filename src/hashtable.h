/*
Implementace prekladace imperativniho jazyka IFJ26
Nazev tymu: IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2
Autori: xtmejvo00 - Vojtech Tmej
*/

#ifndef IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_HASHTABLE_H
#define IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_HASHTABLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
Hash table with implicit chaining of items, i.e. open addressing (variant
TRP-izp, Zadani 2.1).

A generic ADT (Zadani 2.1, option 2): the key is an identifier name, the
value an opaque pointer, so one implementation serves both the scope records
(SymVar) and the function table (SymFunc). The rest of the compiler never
calls this table directly, it goes through the symtable module only.

Keys are not copied. A key must outlive the table; AST names live in the
arena until ast_release_all(), which satisfies that.

Chosen implementation, documented in detail in hashtable.c:
  - hash function: FNV-1a, 32 bit
  - probing: linear, step 1, so the collision chain is given implicitly by
    the probe sequence
  - capacity: a prime, growth takes the next prime from a static table
  - slot state: empty / occupied / deleted (tombstone)
  - maximum load factor 0.7, counting occupied and deleted slots together,
    so a table full of tombstones cannot degrade into a linear scan
  - no operation probes more slots than the capacity; a full table returns
    HT_ERR_INTERNAL instead of looping forever
*/

typedef struct Hashtable Hashtable;

/* Frees one stored value. The table calls it on ht_free and ht_delete. */
typedef void (*HtValueFree)(void* value);

typedef enum
{
    HT_OK,
    HT_DUPLICATE,   /* the key is already there, nothing changed */
    HT_ERR_INTERNAL /* allocation failed, or the table is full */
} HtResult;

/*
Creates an empty table, NULL if allocation fails. free_value is called on
every value the table drops; NULL means the values are not owned by the
table and are only forgotten.
*/
Hashtable* ht_new(HtValueFree free_value);

/* Frees the table and, through free_value, every value still in it; NULL
 * does nothing */
void ht_free(Hashtable* table);

/*
Inserts value under key. HT_DUPLICATE when the key is already present - the
stored value is kept and the new one is not freed, so the caller still owns
it. Grows the table when the load factor would pass 0.7; HT_ERR_INTERNAL
when that allocation fails.

Growing rehashes the slots, so a pointer into the table from an earlier
lookup may stop being valid. Values are not moved: whatever the stored
pointer points at keeps its address.
*/
HtResult ht_insert(Hashtable* table, const char* key, void* value);

/* Returns the value stored under key, NULL if the key is not there. The
 * probe must continue through tombstones, it stops only on an empty slot. */
void* ht_lookup(const Hashtable* table, const char* key);

/*
Deletes key and frees its value through free_value. True when something was
deleted. The slot becomes a tombstone, never empty, so that keys further
along the same chain stay reachable.
*/
bool ht_delete(Hashtable* table, const char* key);

/* Number of keys stored, tombstones excluded */
size_t ht_count(const Hashtable* table);
/* Number of slots, i.e. the current capacity */
size_t ht_capacity(const Hashtable* table);

/*
The hash of key, before it is reduced modulo the capacity. Part of the
interface so the tests can build keys that land in one bucket without
knowing the chosen function.
*/
uint32_t ht_hash(const char* key);

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_HASHTABLE_H
