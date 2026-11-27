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

/**
 * @file
 * @brief Hash table with implicit chaining of items, i.e. open addressing
 *        (variant TRP-izp, Zadani 2.1).
 *
 * A generic ADT (Zadani 2.1, option 2): the key is an identifier name, the
 * value an opaque pointer, so one implementation serves both the scope records
 * (SymVar) and the function table (SymFunc). Only the symtable module calls
 * this table directly.
 *
 * Keys are not copied, so a key has to outlive the table. AST names live in
 * the arena until ast_release_all(), which satisfies that.
 *
 * Chosen implementation, in detail in hashtable.c:
 *   - hash     - FNV-1a, 32 bit
 *   - probing  - linear, step 1, so a collision chain is implicit in the probe
 *   - capacity - a prime, growth takes the next one from a static table
 *   - state    - empty / occupied / deleted (tombstone) per slot
 *   - load     - at most 0.7, counting tombstones in, so a table full of them
 *                cannot degrade into a linear scan
 *
 * No operation probes more slots than the capacity; a full table returns
 * HT_ERR_INTERNAL instead of looping forever.
 *
 * Nothing here checks its arguments: every Hashtable* has to be non-NULL,
 * ht_free excepted, and every key non-NULL and NUL-terminated, in ht_hash too.
 */

/** Opaque table handle; the slots and their layout stay in hashtable.c. */
typedef struct Hashtable Hashtable;

/**
 * @brief Frees one stored value.
 *
 * The table calls it on ht_free and ht_delete.
 */
typedef void (*HtValueFree)(void* value);

/** Outcome of an insert. */
typedef enum
{
    HT_OK,
    HT_DUPLICATE,   /**< the key is already there, nothing changed */
    HT_ERR_INTERNAL /**< allocation failed, or the table is full */
} HtResult;

/**
 * @brief Creates an empty table.
 *
 * @param free_value called on every value the table drops; NULL means the
 *                   values are not owned
 * @return the new table, NULL if allocation fails
 */
Hashtable* ht_new(HtValueFree free_value);

/**
 * @brief Frees the table and, through free_value, every value still in it.
 *
 * @param table table to release; NULL does nothing
 */
void ht_free(Hashtable* table);

/**
 * @brief Inserts value under key, growing the table when the load factor would
 *        pass 0.7.
 *
 * @param table table to insert into
 * @param key   identifier name; not copied, so it has to outlive the table
 * @param value opaque payload handed to free_value on removal
 * @retval HT_OK           stored
 * @retval HT_DUPLICATE    the key was already present, nothing changed
 * @retval HT_ERR_INTERNAL that allocation failed, or the table is full
 *
 * **beware:** HT_DUPLICATE keeps the stored value and does not free the new
 * one, so the caller still owns it. Growth rehashes the slots, so a pointer
 * into the table from an earlier lookup may go stale - the values themselves
 * are not moved, whatever a stored pointer points at keeps its address.
 */
HtResult ht_insert(Hashtable* table, const char* key, void* value);

/**
 * @brief Returns the value stored under key.
 *
 * @param table table to look in
 * @param key   identifier name
 * @return the stored value, NULL if the key is not there
 *
 * **beware:** a stored NULL reads back the same as a miss, so a caller that has
 * to tell the two apart must not store NULL in the first place.
 */
void* ht_lookup(const Hashtable* table, const char* key);

/**
 * @brief Deletes key and frees its value through free_value.
 *
 * The slot becomes a tombstone, never empty, so that keys further along the
 * same chain stay reachable.
 *
 * @param table table to delete from
 * @param key   identifier name
 * @return true if something went away
 */
bool ht_delete(Hashtable* table, const char* key);

/**
 * @brief Number of keys stored, tombstones excluded.
 *
 * @param table table to measure
 */
size_t ht_count(const Hashtable* table);

/**
 * @brief Number of slots, i.e. the current capacity.
 *
 * @param table table to measure
 */
size_t ht_capacity(const Hashtable* table);

/**
 * @brief The hash of key, before it is reduced modulo the capacity.
 *
 * Part of the interface so the tests can build keys that land in one bucket
 * without knowing the chosen function.
 *
 * @param key identifier name; non-NULL and NUL-terminated, unchecked here
 */
uint32_t ht_hash(const char* key);

/**
 * @brief Returns the entries one at a time, in unspecified order.
 *
 * Not insertion order, and different again once the table has grown:
 *
 *     size_t cursor = 0;
 *     const char* key;
 *     void* value;
 *     while (ht_next(table, &cursor, &key, &value)) { ... }
 *
 * @param table  table to walk
 * @param cursor iteration state; starts at 0 and is only ever handed back,
 *               never read or set by the caller
 * @param key    receives the key, may be NULL if that half is not wanted
 * @param value  receives the value, may be NULL if that half is not wanted
 * @return true while entries remain; once the walk ends it stays ended and
 *         further calls keep returning false
 *
 * **beware:** nothing may be inserted between calls. The cursor is a slot
 * index, so a rehash leaves it pointing somewhere meaningless and entries get
 * visited twice or skipped with no way to tell; even an insert without growth
 * may or may not show up, depending on where it lands. ht_delete is fine,
 * including on the entry just returned, since a tombstone moves nothing - but
 * it also frees that value, so read the value before deleting the key. Keys are
 * never owned by the table, so they survive either way.
 */
bool ht_next(const Hashtable* table, size_t* cursor, const char** key,
             void** value);

#endif // IFJ_BUDOUCI_STEVE_JOBS_FIRMA_V2_HASHTABLE_H
