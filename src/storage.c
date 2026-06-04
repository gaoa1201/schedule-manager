#include "schedule.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int split_line_keep_empty(const char *line, char fields[FIELD_COUNT][MAX_LEN]) {
    int field_index = 0;
    size_t pos = 0;

    for (int i = 0; i < FIELD_COUNT; i++) {
        fields[i][0] = '\0';
    }

    for (size_t i = 0; ; i++) {
        char ch = line[i];

        if (ch == '|' || ch == '\0') {
            if (field_index >= FIELD_COUNT) {
                return -1;
            }

            fields[field_index][pos] = '\0';
            field_index++;
            pos = 0;

            if (ch == '\0') {
                break;
            }
        } else {
            if (field_index >= FIELD_COUNT) {
                return -1;
            }

            if (pos < MAX_LEN - 1) {
                fields[field_index][pos++] = ch;
            }
        }
    }

    return field_index;
}

int load_schedules(const char *file_path, ScheduleList *list) {
    FILE *fp = fopen(file_path, "r");

    if (fp == NULL) {
        DEBUG_LOG("data file not found: %s", file_path);
        return 1;
    }

    char line[LINE_LEN];
    int line_no = 0;

    while (fgets(line, sizeof(line), fp) != NULL) {
        line_no++;
        trim_spaces(line);

        if (line[0] == '\0') {
            continue;
        }

        char fields[FIELD_COUNT][MAX_LEN];
        int field_count = split_line_keep_empty(line, fields);

        if (field_count != FIELD_COUNT) {
            DEBUG_LOG("skip malformed line %d: %s", line_no, line);
            continue;
        }

        Schedule item;
        memset(&item, 0, sizeof(item));

        item.id = atoi(fields[0]);
        if (item.id <= 0) {
            DEBUG_LOG("skip invalid id at line %d", line_no);
            continue;
        }

        safe_copy(item.title, fields[1], MAX_LEN);
        safe_copy(item.start_time, fields[2], MAX_LEN);
        safe_copy(item.end_time, fields[3], MAX_LEN);
        safe_copy(item.location, fields[4], MAX_LEN);
        safe_copy(item.note, fields[5], MAX_LEN);
        safe_copy(item.status, fields[6], MAX_LEN);
        safe_copy(item.created_at, fields[7], MAX_LEN);
        safe_copy(item.updated_at, fields[8], MAX_LEN);

        if (!list_append(list, &item)) {
            fclose(fp);
            return 0;
        }

        list->dirty = 0;
    }

    fclose(fp);
    list->dirty = 0;
    list_sort_by_start_time(list);

    return 1;
}

static void write_field(FILE *fp, const char *field) {
    for (size_t i = 0; field[i] != '\0'; i++) {
        char ch = field[i];

        if (ch == '|' || ch == '\n' || ch == '\r') {
            fputc('/', fp);
        } else {
            fputc(ch, fp);
        }
    }
}

int save_schedules_atomic(const char *file_path, const ScheduleList *list) {
    char tmp_path[512];

    if (snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", file_path) >= (int)sizeof(tmp_path)) {
        printf("错误：数据文件路径过长。\n");
        return 0;
    }

    FILE *fp = fopen(tmp_path, "w");
    if (fp == NULL) {
        printf("错误：无法写入临时数据文件。\n");
        return 0;
    }

    for (size_t i = 0; i < list->size; i++) {
        const Schedule *item = &list->items[i];

        fprintf(fp, "%d|", item->id);
        write_field(fp, item->title);
        fputc('|', fp);
        write_field(fp, item->start_time);
        fputc('|', fp);
        write_field(fp, item->end_time);
        fputc('|', fp);
        write_field(fp, item->location);
        fputc('|', fp);
        write_field(fp, item->note);
        fputc('|', fp);
        write_field(fp, item->status);
        fputc('|', fp);
        write_field(fp, item->created_at);
        fputc('|', fp);
        write_field(fp, item->updated_at);
        fputc('\n', fp);
    }

    if (fclose(fp) != 0) {
        printf("错误：保存数据失败。\n");
        remove(tmp_path);
        return 0;
    }

    if (rename(tmp_path, file_path) != 0) {
        printf("错误：无法替换原数据文件。\n");
        remove(tmp_path);
        return 0;
    }

    return 1;
}
