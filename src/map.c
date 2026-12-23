/**
 * @file
 * The map functions.
 *
 * The entries of a map are one array, in the sequence of their keys. A second array has the slots:
 * a table with open addresses that gives the position of the entry of a key. The number of slots is
 * two times the capacity or more. Thus a search always finds an empty slot, and it reads few slots.
 */

#include "shmo/map.h"

#include "shmo/error_code.h"
#include "shmo/hash.h"
#include "shmo/memory_utilities.h"

/* The smallest capacity of a map that has an entry. */
#define MAP_CAPACITY_MIN 8

/* The memory of a map. */
typedef struct map_block {
    void* entries;
    u32* slots;
    usize slot_mask;
} map_block;

static bool32 map_fail(error_code code) {
    error_code_set(code);
    return FALSE;
}

/* Takes the memory for entries and their slots. On failure, the entries are NULL and the arena stays the same. */
static map_block map_take_block(arena* memory, usize capacity, usize size, usize alignment) {
    map_block block = {NULL, NULL, 0};
    usize slot_count = 1;
    usize mark;

    if (memory == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return block;
    }
    if (capacity > MAP_COUNT_MAX) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return block;
    }
    mark = arena_get_mark(memory);
    block.entries = arena_allocate_array_uninitialized(memory, capacity, size, alignment);
    if ((block.entries == NULL) || (capacity == 0)) {
        return block;
    }
    while (slot_count < (2 * capacity)) {
        slot_count *= 2;
    }
    block.slots = ARENA_ALLOCATE_ARRAY(memory, u32, slot_count);
    if (block.slots == NULL) {
        arena_reset(memory, mark);
        block.entries = NULL;
        return block;
    }
    block.slot_mask = slot_count - 1;
    return block;
}

/* Gives the capacity after a capacity that is full, or zero if the map cannot have more entries. */
static usize map_get_next_capacity(usize capacity) {
    if (capacity >= MAP_COUNT_MAX) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return 0;
    }
    return MAX(2 * capacity, MAP_CAPACITY_MIN);
}

/* The first slot of a search. The two halves of the hash value have an effect on it. */
static usize map_get_first_slot(u64 hash, usize slot_mask) { return (usize)(hash ^ (hash >> 32)) & slot_mask; }

/* Puts the position of an entry into the first empty slot. */
static void map_slot_add(u32* slots, usize slot_mask, u64 hash, usize position) {
    usize slot = map_get_first_slot(hash, slot_mask);

    while (slots[slot] != 0) {
        slot = (slot + 1) & slot_mask;
    }
    slots[slot] = (u32)(position + 1);
}

/* ---------------------------------------------------------------------------------------------
 * Keys that are strings
 * ------------------------------------------------------------------------------------------ */

string_map string_map_make(arena* memory, usize count) {
    map_block block = map_take_block(memory, count, sizeof(string_map_entry), COMPILER_ALIGN_OF(string_map_entry));
    string_map self;

    self.entries = (string_map_entry*)block.entries;
    self.count = 0;
    self.capacity = (block.entries != NULL) ? count : 0;
    self.slots = block.slots;
    self.slot_mask = block.slot_mask;
    self.memory = memory;
    return self;
}

/* Gives the entry of a key, or NULL. */
static string_map_entry* string_map_find_entry(const string_map* self, string key, u64 hash) {
    if (self->count == 0) {
        return NULL;
    }
    for (usize slot = map_get_first_slot(hash, self->slot_mask); self->slots[slot] != 0;
         slot = (slot + 1) & self->slot_mask) {
        string_map_entry* entry = &self->entries[self->slots[slot] - 1u];

        if ((entry->hash == hash) && string_match(entry->key, key)) {
            return entry;
        }
    }
    return NULL;
}

/* Gives a map room for more entries. */
static bool32 string_map_grow(string_map* self) {
    usize capacity = map_get_next_capacity(self->capacity);
    map_block block;

    if (capacity == 0) {
        return FALSE;
    }
    block = map_take_block(self->memory, capacity, sizeof(string_map_entry), COMPILER_ALIGN_OF(string_map_entry));
    if (block.entries == NULL) {
        return FALSE;
    }
    if (self->count > 0) {
        memory_copy(block.entries, self->entries, self->count * sizeof(string_map_entry));
    }
    self->entries = (string_map_entry*)block.entries;
    self->capacity = capacity;
    self->slots = block.slots;
    self->slot_mask = block.slot_mask;
    for (usize position = 0; position < self->count; position += 1) {
        map_slot_add(self->slots, self->slot_mask, self->entries[position].hash, position);
    }
    return TRUE;
}

bool32 string_map_set(string_map* self, string key, u64 value) {
    string_map_entry* entry;
    span rest;
    u64 hash;

    if ((self == NULL) || (self->entries == NULL) || ((key.data == NULL) && (key.size > 0))) {
        return map_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    rest = arena_get_free(self->memory);
    if (memory_overlap(key.data, key.size, rest.data, rest.size)) {
        return map_fail(ERROR_CODE_SPAN_OVERLAP);
    }
    hash = hash_string(key);
    entry = string_map_find_entry(self, key, hash);
    if (entry != NULL) {
        entry->value = value;
        return TRUE;
    }
    if ((self->count == self->capacity) && !string_map_grow(self)) {
        return FALSE;
    }
    entry = &self->entries[self->count];
    entry->key = key;
    entry->value = value;
    entry->hash = hash;
    map_slot_add(self->slots, self->slot_mask, hash, self->count);
    self->count += 1;
    return TRUE;
}

bool32 string_map_find(const string_map* self, string key, u64* value) {
    const string_map_entry* entry;

    ASSERT((self != NULL) && ((key.data != NULL) || (key.size == 0)));
    entry = string_map_find_entry(self, key, hash_string(key));
    if (entry == NULL) {
        return FALSE;
    }
    if (value != NULL) {
        *value = entry->value;
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Keys that are numbers
 * ------------------------------------------------------------------------------------------ */

u64_map u64_map_make(arena* memory, usize count) {
    map_block block = map_take_block(memory, count, sizeof(u64_map_entry), COMPILER_ALIGN_OF(u64_map_entry));
    u64_map self;

    self.entries = (u64_map_entry*)block.entries;
    self.count = 0;
    self.capacity = (block.entries != NULL) ? count : 0;
    self.slots = block.slots;
    self.slot_mask = block.slot_mask;
    self.memory = memory;
    return self;
}

/* Gives the entry of a key, or NULL. */
static u64_map_entry* u64_map_find_entry(const u64_map* self, u64 key, u64 hash) {
    if (self->count == 0) {
        return NULL;
    }
    for (usize slot = map_get_first_slot(hash, self->slot_mask); self->slots[slot] != 0;
         slot = (slot + 1) & self->slot_mask) {
        u64_map_entry* entry = &self->entries[self->slots[slot] - 1u];

        if (entry->key == key) {
            return entry;
        }
    }
    return NULL;
}

/* Gives a map room for more entries. */
static bool32 u64_map_grow(u64_map* self) {
    usize capacity = map_get_next_capacity(self->capacity);
    map_block block;

    if (capacity == 0) {
        return FALSE;
    }
    block = map_take_block(self->memory, capacity, sizeof(u64_map_entry), COMPILER_ALIGN_OF(u64_map_entry));
    if (block.entries == NULL) {
        return FALSE;
    }
    if (self->count > 0) {
        memory_copy(block.entries, self->entries, self->count * sizeof(u64_map_entry));
    }
    self->entries = (u64_map_entry*)block.entries;
    self->capacity = capacity;
    self->slots = block.slots;
    self->slot_mask = block.slot_mask;
    for (usize position = 0; position < self->count; position += 1) {
        map_slot_add(self->slots, self->slot_mask, hash_add_u64(HASH_START, self->entries[position].key), position);
    }
    return TRUE;
}

bool32 u64_map_set(u64_map* self, u64 key, u64 value) {
    u64 hash = hash_add_u64(HASH_START, key);
    u64_map_entry* entry;

    if ((self == NULL) || (self->entries == NULL)) {
        return map_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    entry = u64_map_find_entry(self, key, hash);
    if (entry != NULL) {
        entry->value = value;
        return TRUE;
    }
    if ((self->count == self->capacity) && !u64_map_grow(self)) {
        return FALSE;
    }
    entry = &self->entries[self->count];
    entry->key = key;
    entry->value = value;
    map_slot_add(self->slots, self->slot_mask, hash, self->count);
    self->count += 1;
    return TRUE;
}

bool32 u64_map_find(const u64_map* self, u64 key, u64* value) {
    const u64_map_entry* entry;

    ASSERT(self != NULL);
    entry = u64_map_find_entry(self, key, hash_add_u64(HASH_START, key));
    if (entry == NULL) {
        return FALSE;
    }
    if (value != NULL) {
        *value = entry->value;
    }
    return TRUE;
}
