/**
 * @file
 * The sort of an array, and the search in an array that has a sequence.
 *
 * The sort is a merge sort with no recursion. It first sorts short runs in their positions. Then it
 * merges each two adjacent runs, until one run is left. For a merge, the shorter run goes into the
 * memory for the work. Thus this memory has one half of the items at most.
 */

#include "shmo/array.h"

#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"

/* The number of items of a run that the sort makes with insertions. */
#define ARRAY_RUN_COUNT 8

/* The arguments of a sort, and its memory. */
typedef struct array_sort_state {
    u8* items;
    u8* work;
    usize size;
    array_compare_function* compare;
    const void* context;
} array_sort_state;

/* Sorts the items from `start` to `end` with insertions. */
static void array_run_sort(const array_sort_state* self, usize start, usize end) {
    usize size = self->size;

    for (usize index = start + 1; index < end; index += 1) {
        u8* item = self->items + (index * size);
        usize place = index;

        while ((place > start) && (self->compare(self->items + ((place - 1) * size), item, self->context) > 0)) {
            place -= 1;
        }
        if (place != index) {
            u8* target = self->items + (place * size);

            memory_copy(self->work, item, size);
            memory_move(target + size, target, (index - place) * size);
            memory_copy(target, self->work, size);
        }
    }
}

/* Merges the runs [start, middle) and [middle, end). An item of the first run goes before an equal item of the second.
 */
static void array_runs_merge(const array_sort_state* self, usize start, usize middle, usize end) {
    usize size = self->size;
    u8* first = self->items + (start * size);
    u8* second = self->items + (middle * size);
    usize first_count = middle - start;
    usize second_count = end - middle;

    if (self->compare(second - size, second, self->context) <= 0) {
        return;
    }
    if (first_count <= second_count) {
        /* From the start to the end. The items that are left of the second run are in their positions. */
        const u8* saved = self->work;
        u8* output = first;

        memory_copy(self->work, first, first_count * size);
        while (first_count > 0) {
            if ((second_count > 0) && (self->compare(saved, second, self->context) > 0)) {
                memory_copy(output, second, size);
                second += size;
                second_count -= 1;
            } else {
                memory_copy(output, saved, size);
                saved += size;
                first_count -= 1;
            }
            output += size;
        }
    } else {
        /* From the end to the start. The items that are left of the first run are in their positions. */
        u8* output = self->items + (end * size);

        memory_copy(self->work, second, second_count * size);
        while (second_count > 0) {
            const u8* saved_last = self->work + ((second_count - 1) * size);
            const u8* first_last = (first_count > 0) ? (first + ((first_count - 1) * size)) : NULL;

            output -= size;
            if ((first_last != NULL) && (self->compare(first_last, saved_last, self->context) > 0)) {
                memory_copy(output, first_last, size);
                first_count -= 1;
            } else {
                memory_copy(output, saved_last, size);
                second_count -= 1;
            }
        }
    }
}

bool32 array_sort(arena* memory, void* items, usize count, usize size, array_compare_function* compare,
                  const void* context) {
    array_sort_state state;
    span rest = arena_get_free(memory);
    usize alignment;
    usize mark;

    if ((memory == NULL) || (compare == NULL) || (size == 0) || ((items == NULL) && (count > 0))) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    if (count > (USIZE_MAX / size)) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return FALSE;
    }
    if (memory_overlap(items, count * size, rest.data, rest.size)) {
        error_code_set(ERROR_CODE_SPAN_OVERLAP);
        return FALSE;
    }

    /* The type of the items permits the address of the array, and its size is a multiple of its
     * alignment. Thus the lowest bit of the two is an alignment that the type permits. */
    alignment = (usize)((uptr)items | (uptr)size);
    alignment &= 0u - alignment;
    mark = arena_get_mark(memory);
    state.work = (u8*)arena_allocate_uninitialized(memory, ((count > 1) ? (count / 2) : 0) * size, alignment);
    if (state.work == NULL) {
        return FALSE;
    }
    state.items = (u8*)items;
    state.size = size;
    state.compare = compare;
    state.context = context;

    for (usize start = 0; start < count;) {
        usize end = start + MIN(count - start, ARRAY_RUN_COUNT);

        array_run_sort(&state, start, end);
        start = end;
    }
    for (usize width = ARRAY_RUN_COUNT; width < count;) {
        for (usize start = 0; (count - start) > width;) {
            usize middle = start + width;
            usize end = middle + MIN(count - middle, width);

            array_runs_merge(&state, start, middle, end);
            start = end;
        }
        if (width > (count / 2)) {
            break;
        }
        width *= 2;
    }
    arena_reset(memory, mark);
    return TRUE;
}

usize array_find_first(const void* items, usize count, usize size, const void* key, array_compare_function* compare,
                       const void* context) {
    const u8* bytes = (const u8*)items;
    usize start = 0;
    usize end = count;

    ASSERT(((items != NULL) || (count == 0)) && (compare != NULL));
    while (start < end) {
        usize middle = start + ((end - start) / 2);

        if (compare(bytes + (middle * size), key, context) < 0) {
            start = middle + 1;
        } else {
            end = middle;
        }
    }
    return start;
}
