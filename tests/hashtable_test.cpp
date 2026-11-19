// The TRP-izp hash table (#17, covers #16).
//
// Open addressing, so a collision chain is implicit in the probe sequence and
// a delete may only leave a tombstone behind (Zadani 2.1, p.4). Most of what
// follows tests that one consequence from a different angle: a probe has to
// walk through a tombstone, an insert may recycle one but only after the
// probe has hit an empty slot, and tombstones count towards the load factor.
//
// The keys are built so that the collisions are real rather than assumed -
// CollidingKeys asks ht_hash which keys share a bucket at the current
// capacity, instead of hoping that two literals happen to.

#include <gtest/gtest.h>

#include <cassert>
#include <cstdlib>
#include <string>
#include <vector>

extern "C"
{
#include "../src/hashtable.h"
}

namespace
{
int g_freed = 0;

void CountingFree(void* value)
{
    ++g_freed;
    free(value);
}

int* NewInt(int value)
{
    int* owned = static_cast<int*>(malloc(sizeof(int)));
    EXPECT_NE(owned, nullptr);
    *owned = value;
    return owned;
}

// Keys are not copied by the table, so a key has to outlive it. The vector is
// reserved up front - without that a reallocation would move the strings and
// dangle every pointer already handed out.
class KeyPool
{
  public:
    explicit KeyPool(size_t expected)
    {
        keys_.reserve(expected);
    }

    const char* Add(const std::string& key)
    {
        // beware: short keys live inside the std::string itself (SSO), so
        // exceeding the reserve has to fail here - a test that quietly reads
        // freed memory would pass anyway.
        assert(keys_.size() < keys_.capacity());
        keys_.push_back(key);
        return keys_.back().c_str();
    }

  private:
    std::vector<std::string> keys_;
};

class HashtableTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        g_freed = 0;
    }
};

// Two keys that land in the same bucket, whatever ht_hash does. The first one
// takes the bucket, the second is pushed one probe further - which is exactly
// the shape the tombstone tests need.
bool FindCollidingPair(const Hashtable* table, KeyPool& pool,
                       const char** first, const char** second)
{
    const size_t capacity = ht_capacity(table);
    if (capacity == 0)
    {
        return false;
    }

    std::vector<const char*> seen(capacity, nullptr);
    for (int i = 0; i < 4096; ++i)
    {
        const char* key = pool.Add("key" + std::to_string(i));
        const size_t bucket = ht_hash(key) % capacity;
        if (seen[bucket] != nullptr)
        {
            *first = seen[bucket];
            *second = key;
            return true;
        }
        seen[bucket] = key;
    }
    return false;
}

// --- insert, lookup, delete ----------------------------------------------
TEST_F(HashtableTest, NewTableIsEmptyAndHasSlots)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);
    EXPECT_EQ(ht_count(table), 0u);
    // A capacity of zero would make the first modulo a division by zero.
    EXPECT_GT(ht_capacity(table), 0u);
    ht_free(table);
}

TEST_F(HashtableTest, InsertThenLookupReturnsTheValue)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);

    int value = 42;
    EXPECT_EQ(ht_insert(table, "foo", &value), HT_OK);
    EXPECT_EQ(ht_lookup(table, "foo"), &value);
    EXPECT_EQ(ht_count(table), 1u);

    ht_free(table);
}

TEST_F(HashtableTest, LookupOfMissingKeyReturnsNull)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);

    int value = 1;
    ASSERT_EQ(ht_insert(table, "foo", &value), HT_OK);
    EXPECT_EQ(ht_lookup(table, "bar"), nullptr);
    // An empty table must not report a hit either.
    EXPECT_EQ(ht_lookup(table, ""), nullptr);

    ht_free(table);
}

TEST_F(HashtableTest, DuplicateKeyKeepsTheStoredValue)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);

    int first = 1;
    int second = 2;
    ASSERT_EQ(ht_insert(table, "foo", &first), HT_OK);
    // This is error 4 in symtable, so it must be told apart from a
    // successful insert and from an internal error.
    EXPECT_EQ(ht_insert(table, "foo", &second), HT_DUPLICATE);
    EXPECT_EQ(ht_lookup(table, "foo"), &first);
    EXPECT_EQ(ht_count(table), 1u);

    ht_free(table);
}

TEST_F(HashtableTest, CollidingKeysAreBothFound)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);
    KeyPool pool(4096);

    const char* first = nullptr;
    const char* second = nullptr;
    ASSERT_TRUE(FindCollidingPair(table, pool, &first, &second));

    int a = 1;
    int b = 2;
    ASSERT_EQ(ht_insert(table, first, &a), HT_OK);
    ASSERT_EQ(ht_insert(table, second, &b), HT_OK);

    EXPECT_EQ(ht_lookup(table, first), &a);
    EXPECT_EQ(ht_lookup(table, second), &b);
    EXPECT_EQ(ht_count(table), 2u);

    ht_free(table);
}

// --- tombstones ----------------------------------------------------------
// The classic open-addressing bug: deleting the head of a chain must not
// cut off what sits behind it. A lookup has to walk through the tombstone.
TEST_F(HashtableTest, LookupWalksThroughATombstone)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);
    KeyPool pool(4096);

    const char* head = nullptr;
    const char* behind = nullptr;
    ASSERT_TRUE(FindCollidingPair(table, pool, &head, &behind));

    int a = 1;
    int b = 2;
    ASSERT_EQ(ht_insert(table, head, &a), HT_OK);
    ASSERT_EQ(ht_insert(table, behind, &b), HT_OK);

    EXPECT_TRUE(ht_delete(table, head));
    EXPECT_EQ(ht_lookup(table, head), nullptr);
    EXPECT_EQ(ht_lookup(table, behind), &b);
    EXPECT_EQ(ht_count(table), 1u);

    ht_free(table);
}

// An insert may recycle a tombstone, but only after the probe has reached
// an empty slot - otherwise the same key ends up stored twice.
TEST_F(HashtableTest, ReinsertBehindATombstoneDoesNotDuplicate)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);
    KeyPool pool(4096);

    const char* head = nullptr;
    const char* behind = nullptr;
    ASSERT_TRUE(FindCollidingPair(table, pool, &head, &behind));

    int a = 1;
    int b = 2;
    ASSERT_EQ(ht_insert(table, head, &a), HT_OK);
    ASSERT_EQ(ht_insert(table, behind, &b), HT_OK);
    ASSERT_TRUE(ht_delete(table, head));

    // behind is further along the same chain and still stored, so this
    // must be refused even though the chain starts with a free tombstone.
    int other = 3;
    EXPECT_EQ(ht_insert(table, behind, &other), HT_DUPLICATE);
    EXPECT_EQ(ht_lookup(table, behind), &b);
    EXPECT_EQ(ht_count(table), 1u);

    ht_free(table);
}

TEST_F(HashtableTest, DeletedKeyCanBeInsertedAgain)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);

    int first = 1;
    int second = 2;
    ASSERT_EQ(ht_insert(table, "foo", &first), HT_OK);
    ASSERT_TRUE(ht_delete(table, "foo"));

    EXPECT_EQ(ht_insert(table, "foo", &second), HT_OK);
    EXPECT_EQ(ht_lookup(table, "foo"), &second);
    EXPECT_EQ(ht_count(table), 1u);

    ht_free(table);
}

TEST_F(HashtableTest, DeleteOfMissingKeyChangesNothing)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);

    int value = 1;
    ASSERT_EQ(ht_insert(table, "foo", &value), HT_OK);

    EXPECT_FALSE(ht_delete(table, "bar"));
    EXPECT_EQ(ht_count(table), 1u);
    EXPECT_EQ(ht_lookup(table, "foo"), &value);

    ht_free(table);
}

TEST_F(HashtableTest, DeleteFreesTheValue)
{
    Hashtable* table = ht_new(CountingFree);
    ASSERT_NE(table, nullptr);

    ASSERT_EQ(ht_insert(table, "foo", NewInt(1)), HT_OK);
    EXPECT_TRUE(ht_delete(table, "foo"));
    EXPECT_EQ(g_freed, 1);

    ht_free(table);
    // Nothing left to free, the value is already gone.
    EXPECT_EQ(g_freed, 1);
}

TEST_F(HashtableTest, FreeFreesEveryStoredValue)
{
    Hashtable* table = ht_new(CountingFree);
    ASSERT_NE(table, nullptr);
    KeyPool pool(32);

    for (int i = 0; i < 16; ++i)
    {
        ASSERT_EQ(
            ht_insert(table, pool.Add("v" + std::to_string(i)), NewInt(i)),
            HT_OK);
    }

    ht_free(table);
    EXPECT_EQ(g_freed, 16);
}

TEST_F(HashtableTest, RejectedDuplicateDoesNotFreeTheCallersValue)
{
    Hashtable* table = ht_new(CountingFree);
    ASSERT_NE(table, nullptr);

    int* stored = NewInt(1);
    ASSERT_EQ(ht_insert(table, "foo", stored), HT_OK);

    // The table refused the value, so it did not take ownership of it -
    // freeing it here is the caller's job and must not double free.
    int* refused = NewInt(2);
    ASSERT_EQ(ht_insert(table, "foo", refused), HT_DUPLICATE);
    EXPECT_EQ(g_freed, 0);
    free(refused);

    ht_free(table);
    EXPECT_EQ(g_freed, 1);
}

// --- growth and the load factor ------------------------------------------
TEST_F(HashtableTest, GrowthKeepsEveryKey)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);

    const size_t initial = ht_capacity(table);
    ASSERT_GT(initial, 0u);

    // More than 0.7 * initial, so the table has to grow at least once.
    const size_t count = initial * 2;
    KeyPool pool(count);
    std::vector<const char*> keys;
    std::vector<int> values(count);
    keys.reserve(count);

    for (size_t i = 0; i < count; ++i)
    {
        keys.push_back(pool.Add("grow" + std::to_string(i)));
        values[i] = static_cast<int>(i);
        ASSERT_EQ(ht_insert(table, keys[i], &values[i]), HT_OK)
            << "insert failed at " << i;
    }

    EXPECT_GT(ht_capacity(table), initial);
    EXPECT_EQ(ht_count(table), count);
    for (size_t i = 0; i < count; ++i)
    {
        EXPECT_EQ(ht_lookup(table, keys[i]), &values[i])
            << "lost key " << keys[i] << " after growth";
    }

    ht_free(table);
}

// Growth rehashes the slots, but it must not move what the stored
// pointers point at - symtable hands those addresses to semantic
// analysis, which writes through them.
TEST_F(HashtableTest, GrowthDoesNotMoveTheValues)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);

    int pinned = 7;
    ASSERT_EQ(ht_insert(table, "pinned", &pinned), HT_OK);

    const size_t initial = ht_capacity(table);
    ASSERT_GT(initial, 0u);
    KeyPool pool(initial * 2);
    std::vector<int> values(initial * 2);
    for (size_t i = 0; i < initial * 2; ++i)
    {
        values[i] = static_cast<int>(i);
        ASSERT_EQ(
            ht_insert(table, pool.Add("f" + std::to_string(i)), &values[i]),
            HT_OK);
    }
    ASSERT_GT(ht_capacity(table), initial);

    EXPECT_EQ(ht_lookup(table, "pinned"), &pinned);
    EXPECT_EQ(*static_cast<int*>(ht_lookup(table, "pinned")), 7);

    ht_free(table);
}

// Tombstones count towards the load factor. If they do not, this fills
// the table with them until an insert has nowhere left to probe.
TEST_F(HashtableTest, RepeatedFillAndDeleteDoesNotExhaustTheTable)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);

    const size_t initial = ht_capacity(table);
    ASSERT_GT(initial, 0u);

    int value = 1;
    KeyPool pool(initial * 12);
    for (int round = 0; round < 10; ++round)
    {
        std::vector<const char*> keys;
        keys.reserve(initial);
        for (size_t i = 0; i < initial; ++i)
        {
            keys.push_back(pool.Add("r" + std::to_string(round) + "k" +
                                    std::to_string(i)));
            ASSERT_EQ(ht_insert(table, keys[i], &value), HT_OK)
                << "insert failed in round " << round << " at " << i;
        }
        for (size_t i = 0; i < initial; ++i)
        {
            ASSERT_TRUE(ht_delete(table, keys[i]));
        }
        ASSERT_EQ(ht_count(table), 0u);
    }

    ht_free(table);
}

// --- iteration -----------------------------------------------------------
// Codegen hoists a DEFVAR for every local to the function entry, so it has to
// walk a whole scope. The walk also has to survive a rehash - the keys end up
// in different slots, but each one still comes up exactly once.
TEST_F(HashtableTest, IterationVisitsEveryEntryOnce)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);

    // An empty table yields nothing at all.
    size_t cursor = 0;
    EXPECT_FALSE(ht_next(table, &cursor, nullptr, nullptr));

    const size_t initial = ht_capacity(table);
    ASSERT_GT(initial, 0u);

    // Enough keys to force at least one rehash along the way.
    const size_t count = initial * 2;
    KeyPool pool(count);
    std::vector<const char*> keys;
    std::vector<int> values(count);
    keys.reserve(count);

    for (size_t i = 0; i < count; ++i)
    {
        keys.push_back(pool.Add("it" + std::to_string(i)));
        values[i] = static_cast<int>(i);
        ASSERT_EQ(ht_insert(table, keys[i], &values[i]), HT_OK)
            << "insert failed at " << i;
    }
    ASSERT_GT(ht_capacity(table), initial);

    std::vector<int> seen(count, 0);
    const char* key = nullptr;
    void* value = nullptr;
    size_t visited = 0;

    cursor = 0;
    while (ht_next(table, &cursor, &key, &value))
    {
        const int i = *static_cast<int*>(value);
        ASSERT_GE(i, 0);
        ASSERT_LT(static_cast<size_t>(i), count);
        // The two out-params have to match each other, not just both be set.
        EXPECT_STREQ(key, keys[i]);
        ++seen[i];
        ++visited;
    }

    EXPECT_EQ(visited, count);
    EXPECT_EQ(visited, ht_count(table));
    for (size_t i = 0; i < count; ++i)
    {
        EXPECT_EQ(seen[i], 1)
            << "key " << keys[i] << " visited " << seen[i] << " times";
    }

    ht_free(table);
}

// A walk started after some deletes has to skip the tombstones. Handing them
// out too would mean the NULL key and value ht_delete leaves behind, and more
// entries than the table holds.
TEST_F(HashtableTest, IterationSkipsTombstones)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);

    // Few enough to stay under the load factor, so nothing grows and the
    // tombstones really do stay in the array.
    const size_t count = 8;
    const size_t capacity_before = ht_capacity(table);
    KeyPool pool(count);
    std::vector<const char*> keys;
    std::vector<int> values(count);
    keys.reserve(count);
    for (size_t i = 0; i < count; ++i)
    {
        keys.push_back(pool.Add("tomb" + std::to_string(i)));
        values[i] = static_cast<int>(i);
        ASSERT_EQ(ht_insert(table, keys[i], &values[i]), HT_OK)
            << "insert failed at " << i;
    }
    ASSERT_EQ(ht_capacity(table), capacity_before);

    // Drop every other key, then walk the table from the start again.
    for (size_t i = 0; i < count; i += 2)
    {
        ASSERT_TRUE(ht_delete(table, keys[i]));
    }
    ASSERT_EQ(ht_count(table), count / 2);
    ASSERT_EQ(ht_capacity(table), capacity_before);

    size_t cursor = 0;
    const char* key = nullptr;
    void* value = nullptr;
    size_t visited = 0;
    while (ht_next(table, &cursor, &key, &value))
    {
        ASSERT_NE(key, nullptr);
        ASSERT_NE(value, nullptr);
        const int stored = *static_cast<int*>(value);
        // Only the odd ones survived.
        EXPECT_EQ(stored % 2, 1) << "visited deleted key " << stored;
        EXPECT_STREQ(key, keys[stored]);
        ++visited;
    }

    EXPECT_EQ(visited, count / 2);
    EXPECT_EQ(visited, ht_count(table));

    ht_free(table);
}

// Once the walk is over the cursor parks on the capacity, so a caller that
// keeps calling just gets false forever instead of starting over.
TEST_F(HashtableTest, IterationStaysFinishedOnceItEnds)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);

    int value = 1;
    ASSERT_EQ(ht_insert(table, "only", &value), HT_OK);

    size_t cursor = 0;
    ASSERT_TRUE(ht_next(table, &cursor, nullptr, nullptr));
    for (int i = 0; i < 3; ++i)
    {
        EXPECT_FALSE(ht_next(table, &cursor, nullptr, nullptr))
            << "walk restarted on call " << i;
    }

    ht_free(table);
}

// Only after the keys, or only after the values - pass NULL for the other
// half.
TEST_F(HashtableTest, IterationAcceptsNullOutParams)
{
    Hashtable* table = ht_new(nullptr);
    ASSERT_NE(table, nullptr);

    int value = 5;
    ASSERT_EQ(ht_insert(table, "key", &value), HT_OK);

    size_t cursor = 0;
    const char* key_only = nullptr;
    ASSERT_TRUE(ht_next(table, &cursor, &key_only, nullptr));
    EXPECT_STREQ(key_only, "key");

    cursor = 0;
    void* value_only = nullptr;
    ASSERT_TRUE(ht_next(table, &cursor, nullptr, &value_only));
    EXPECT_EQ(value_only, &value);

    cursor = 0;
    EXPECT_TRUE(ht_next(table, &cursor, nullptr, nullptr));

    ht_free(table);
}

// Deleting during a walk is allowed: the slot turns into a tombstone, nothing
// moves, the cursor stays meaningful and the rest of the entries still come.
// beware: the value is read before the delete, as the header asks - ht_delete
// frees it, so after that it would dangle.
TEST_F(HashtableTest, IterationToleratesDeletingTheCurrentEntry)
{
    Hashtable* table = ht_new(CountingFree);
    ASSERT_NE(table, nullptr);

    const size_t count = 20;
    KeyPool pool(count);
    std::vector<const char*> keys;
    keys.reserve(count);
    for (size_t i = 0; i < count; ++i)
    {
        keys.push_back(pool.Add("del" + std::to_string(i)));
        ASSERT_EQ(ht_insert(table, keys[i], NewInt(static_cast<int>(i))), HT_OK)
            << "insert failed at " << i;
    }

    size_t cursor = 0;
    const char* key = nullptr;
    void* value = nullptr;
    size_t visited = 0;
    size_t deleted = 0;

    while (ht_next(table, &cursor, &key, &value))
    {
        const int stored = *static_cast<int*>(value);
        ++visited;
        if (stored % 2 == 0)
        {
            ASSERT_TRUE(ht_delete(table, key));
            ++deleted;
        }
    }

    EXPECT_EQ(visited, count);
    EXPECT_EQ(deleted, count / 2);
    EXPECT_EQ(ht_count(table), count - deleted);
    EXPECT_EQ(g_freed, static_cast<int>(deleted));

    ht_free(table);
    // The survivors are freed by ht_free, so everything is accounted for.
    EXPECT_EQ(g_freed, static_cast<int>(count));
}

// --- odds and ends -------------------------------------------------------
TEST_F(HashtableTest, FreeOfNullIsSafe)
{
    ht_free(nullptr);
}

TEST_F(HashtableTest, HashIsStableForEqualKeys)
{
    // Same content, different addresses: the hash has to come from the
    // characters, not from the pointer.
    const std::string first = "identifier";
    const std::string second = "identifier";
    EXPECT_EQ(ht_hash(first.c_str()), ht_hash(second.c_str()));
    EXPECT_NE(ht_hash("a"), ht_hash("b"));
}
} // namespace
