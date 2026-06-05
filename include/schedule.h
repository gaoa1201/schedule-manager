#ifndef SCHEDULE_H
#define SCHEDULE_H

#include <stddef.h>
#include <time.h>

#define DEFAULT_DATA_FILE "schedules.txt"
#define MAX_LEN 256
#define LINE_LEN 8192
#define FIELD_COUNT 9

typedef struct {
    int id;
    char title[MAX_LEN];
    char start_time[MAX_LEN];
    char end_time[MAX_LEN];
    char location[MAX_LEN];
    char note[MAX_LEN];
    char status[MAX_LEN];
    char created_at[MAX_LEN];
    char updated_at[MAX_LEN];
} Schedule;

typedef struct {
    Schedule *items;
    size_t size;
    size_t capacity;
    int dirty;
} ScheduleList;

#ifdef DEBUG
#include <stdio.h>
#define DEBUG_LOG(...)                         \
    do {                                       \
        fprintf(stderr, "[DEBUG] ");           \
        fprintf(stderr, __VA_ARGS__);          \
        fprintf(stderr, "\n");                \
    } while (0)
#else
#define DEBUG_LOG(...) do { } while (0)
#endif

/* list.c */
void list_init(ScheduleList *list);
void list_free(ScheduleList *list);
int list_append(ScheduleList *list, const Schedule *item);
int list_remove_at(ScheduleList *list, size_t index);
int list_find_index_by_id(const ScheduleList *list, int id);
int list_next_id(const ScheduleList *list);
void list_sort_by_start_time(ScheduleList *list);

/* storage.c */
int load_schedules(const char *file_path, ScheduleList *list);
int save_schedules_atomic(const char *file_path, const ScheduleList *list);

/* utils.c */
void setup_ctrl_z_cancel(void);
void restore_ctrl_z_cancel(void);
int input_cancel_requested(void);
void input_clear_cancel_requested(void);
void clear_screen(void);
void wait_enter(void);
void safe_copy(char *dest, const char *src, size_t size);
void trim_spaces(char *str);
void input_line(const char *prompt, char *buffer, size_t size);
void input_required(const char *prompt, char *buffer, size_t size);
void input_datetime(const char *prompt, char *buffer, size_t size);
void get_now_string(char *buffer, size_t size);
void sanitize_field(char *str);
int parse_datetime(const char *text, time_t *out_time, int end_of_day);
int format_datetime(time_t value, char *buffer, size_t size);

/* ui.c */
void run_app(const char *data_file);

#endif
