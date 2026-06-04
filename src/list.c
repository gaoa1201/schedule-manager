#include "schedule.h"

#include <stdlib.h>
#include <string.h>

void list_init(ScheduleList *list) {
    list->items = NULL;
    list->size = 0;
    list->capacity = 0;
    list->dirty = 0;
}

void list_free(ScheduleList *list) {
    free(list->items);
    list->items = NULL;
    list->size = 0;
    list->capacity = 0;
    list->dirty = 0;
}

static int list_reserve(ScheduleList *list, size_t new_capacity) {
    if (new_capacity <= list->capacity) {
        return 1;
    }

    Schedule *new_items = (Schedule *)realloc(list->items, new_capacity * sizeof(Schedule));
    if (new_items == NULL) {
        return 0;
    }

    list->items = new_items;
    list->capacity = new_capacity;
    return 1;
}

int list_append(ScheduleList *list, const Schedule *item) {
    if (list->size == list->capacity) {
        size_t new_capacity = (list->capacity == 0) ? 16 : list->capacity * 2;

        if (!list_reserve(list, new_capacity)) {
            return 0;
        }
    }

    list->items[list->size] = *item;
    list->size++;
    list->dirty = 1;

    return 1;
}

int list_remove_at(ScheduleList *list, size_t index) {
    if (index >= list->size) {
        return 0;
    }

    for (size_t i = index; i + 1 < list->size; i++) {
        list->items[i] = list->items[i + 1];
    }

    list->size--;
    list->dirty = 1;

    return 1;
}

int list_find_index_by_id(const ScheduleList *list, int id) {
    for (size_t i = 0; i < list->size; i++) {
        if (list->items[i].id == id) {
            return (int)i;
        }
    }

    return -1;
}

int list_next_id(const ScheduleList *list) {
    int max_id = 0;

    for (size_t i = 0; i < list->size; i++) {
        if (list->items[i].id > max_id) {
            max_id = list->items[i].id;
        }
    }

    return max_id + 1;
}

static int compare_by_start_time(const void *a, const void *b) {
    const Schedule *left = (const Schedule *)a;
    const Schedule *right = (const Schedule *)b;

    time_t left_time = 0;
    time_t right_time = 0;

    int left_ok = parse_datetime(left->start_time, &left_time, 0);
    int right_ok = parse_datetime(right->start_time, &right_time, 0);

    if (left_ok && right_ok) {
        if (left_time < right_time) {
            return -1;
        }

        if (left_time > right_time) {
            return 1;
        }

        return left->id - right->id;
    }

    return strcmp(left->start_time, right->start_time);
}

void list_sort_by_start_time(ScheduleList *list) {
    if (list->size > 1) {
        qsort(list->items, list->size, sizeof(Schedule), compare_by_start_time);
    }
}
