#include "schedule.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define C_RESET   "\033[0m"
#define C_BOLD    "\033[1m"
#define C_DIM     "\033[2m"
#define C_RED     "\033[1;31m"
#define C_GREEN   "\033[1;32m"
#define C_YELLOW  "\033[1;33m"
#define C_BLUE    "\033[1;34m"
#define C_CYAN    "\033[1;36m"
#define C_WHITE   "\033[1;37m"

#define MAX_RESULT_COUNT 4096

static int save_if_dirty(const char *data_file, ScheduleList *list) {
    if (!list->dirty) {
        return 1;
    }

    list_sort_by_start_time(list);

    if (!save_schedules_atomic(data_file, list)) {
        return 0;
    }

    list->dirty = 0;
    return 1;
}

static const char *show_empty(const char *text) {
    if (text == NULL || text[0] == '\0') {
        return "-";
    }

    return text;
}

static void print_title(const char *title) {
    printf(C_CYAN "============================================================\n" C_RESET);
    printf(C_BOLD C_CYAN "                  %s\n" C_RESET, title);
    printf(C_CYAN "============================================================\n" C_RESET);
}

static void print_success(const char *message) {
    printf(C_GREEN "✓ %s\n" C_RESET, message);
}

static void print_error(const char *message) {
    printf(C_RED "✗ %s\n" C_RESET, message);
}

static void print_warning(const char *message) {
    printf(C_YELLOW "%s\n" C_RESET, message);
}

static void print_schedule_summary(const Schedule *item) {
    printf(C_CYAN "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n" C_RESET);
    printf(C_BOLD C_WHITE "【标题】%s\n" C_RESET, show_empty(item->title));
    printf(C_BLUE "【时间】%s ~ %s\n" C_RESET,
           show_empty(item->start_time),
           show_empty(item->end_time));

    if (strcmp(item->status, "已完成") == 0) {
        printf(C_GREEN "【状态】%s\n" C_RESET, show_empty(item->status));
    } else {
        printf(C_YELLOW "【状态】%s\n" C_RESET, show_empty(item->status));
    }

    printf("【地点】%s\n", show_empty(item->location));
    printf("【备注】%s\n", show_empty(item->note));
    printf(C_DIM "ID：%d，输入该 ID 可查看详情/管理\n" C_RESET, item->id);
}

static void print_schedule_detail(const Schedule *item) {
    printf(C_CYAN "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n" C_RESET);
    printf(C_BOLD C_WHITE "标题     ：%s\n" C_RESET, show_empty(item->title));
    printf("ID       ：%d\n", item->id);
    printf("开始时间 ：%s\n", show_empty(item->start_time));
    printf("结束时间 ：%s\n", show_empty(item->end_time));
    printf("地点     ：%s\n", show_empty(item->location));
    printf("备注     ：%s\n", show_empty(item->note));

    if (strcmp(item->status, "已完成") == 0) {
        printf(C_GREEN "状态     ：%s\n" C_RESET, show_empty(item->status));
    } else {
        printf(C_YELLOW "状态     ：%s\n" C_RESET, show_empty(item->status));
    }

    printf("创建时间 ：%s\n", show_empty(item->created_at));
    printf("修改时间 ：%s\n", show_empty(item->updated_at));
    printf(C_CYAN "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n" C_RESET);
}

static void print_schedule_brief(const Schedule *item) {
    printf(C_DIM "[%d]" C_RESET " %s ~ %s | %s | ",
           item->id,
           show_empty(item->start_time),
           show_empty(item->end_time),
           show_empty(item->title));

    if (strcmp(item->status, "已完成") == 0) {
        printf(C_GREEN "%s" C_RESET, item->status);
    } else {
        printf(C_YELLOW "%s" C_RESET, item->status);
    }

    printf("\n");
}

static int parse_duration_minutes(const char *text, long *minutes) {
    long value = 0;
    char extra = '\0';

    if (sscanf(text, "%ld %c", &value, &extra) != 1) {
        return 0;
    }

    if (value < 0) {
        return 0;
    }

    *minutes = value;
    return 1;
}

static void show_brief_list(ScheduleList *list) {
    list_sort_by_start_time(list);

    for (size_t i = 0; i < list->size; i++) {
        print_schedule_brief(&list->items[i]);
    }
}

static int prompt_id(const char *prompt, int *out_id) {
    char buffer[MAX_LEN];

    input_required(prompt, buffer, MAX_LEN);

    if (sscanf(buffer, "%d", out_id) != 1 || *out_id <= 0) {
        print_error("ID 必须是正整数。");
        return 0;
    }

    return 1;
}

static void add_schedule_ui(const char *data_file, ScheduleList *list) {
    clear_screen();
    print_title("新建日程");

    Schedule item;
    memset(&item, 0, sizeof(item));

    item.id = list_next_id(list);

    input_required("请输入标题：", item.title, MAX_LEN);
    input_datetime("请输入开始时间，例如 2026-06-05 14:00：", item.start_time, MAX_LEN);

    time_t start_time = 0;
    parse_datetime(item.start_time, &start_time, 0);

    char duration_text[MAX_LEN];
    input_line("请输入持续时间，单位为分钟；直接回车则手动输入结束时间，例如 0、30、90：", duration_text, MAX_LEN);

    if (duration_text[0] != '\0') {
        long duration_minutes = 0;

        if (!parse_duration_minutes(duration_text, &duration_minutes)) {
            print_error("持续时间格式错误，请输入非负整数分钟，例如 0、30、90。");
            wait_enter();
            return;
        }

        if (duration_minutes > LONG_MAX / 60) {
            print_error("持续时间过大。");
            wait_enter();
            return;
        }

        time_t calculated_end_time = start_time + duration_minutes * 60;

        if (!format_datetime(calculated_end_time, item.end_time, MAX_LEN)) {
            print_error("结束时间计算失败。");
            wait_enter();
            return;
        }

        printf(C_GREEN "已自动计算结束时间：%s\n" C_RESET, item.end_time);
    } else {
        input_datetime("请输入结束时间，例如 2026-06-05 16:00：", item.end_time, MAX_LEN);
    }

    input_line("请输入地点，可留空：", item.location, MAX_LEN);
    input_line("请输入备注，可留空：", item.note, MAX_LEN);

    time_t end_time = 0;
    parse_datetime(item.end_time, &end_time, 0);

    if (difftime(end_time, start_time) < 0) {
        print_error("结束时间不能早于开始时间。");
        wait_enter();
        return;
    }

    safe_copy(item.status, "未完成", MAX_LEN);
    get_now_string(item.created_at, MAX_LEN);
    safe_copy(item.updated_at, item.created_at, MAX_LEN);

    sanitize_field(item.title);
    sanitize_field(item.location);
    sanitize_field(item.note);

    if (!list_append(list, &item)) {
        print_error("内存不足，无法添加日程。");
        wait_enter();
        return;
    }

    if (save_if_dirty(data_file, list)) {
        print_success("日程创建成功。");
        print_schedule_summary(&item);
    }

    wait_enter();
}

static void show_result_list(ScheduleList *list, const int *indices, size_t result_count) {
    if (result_count == 0) {
        print_warning("没有找到符合条件的日程。");
        return;
    }

    for (size_t i = 0; i < result_count; i++) {
        print_schedule_summary(&list->items[indices[i]]);
    }
}

static void modify_schedule_ui(const char *data_file, ScheduleList *list, int index) {
    clear_screen();
    print_title("修改日程");

    Schedule *item = &list->items[index];

    printf("当前日程：\n");
    print_schedule_detail(item);

    printf("\n直接回车表示保持原内容不变。地点或备注输入 - 表示清空。\n\n");

    char input[MAX_LEN];

    printf("标题 [%s]：", show_empty(item->title));
    if (fgets(input, sizeof(input), stdin) != NULL) {
        trim_spaces(input);
        if (input[0] != '\0') {
            sanitize_field(input);
            safe_copy(item->title, input, MAX_LEN);
            list->dirty = 1;
        }
    }

    printf("开始时间 [%s]：", show_empty(item->start_time));
    if (fgets(input, sizeof(input), stdin) != NULL) {
        trim_spaces(input);
        if (input[0] != '\0') {
            if (!parse_datetime(input, NULL, 0)) {
                print_error("开始时间格式错误。");
                wait_enter();
                return;
            }

            safe_copy(item->start_time, input, MAX_LEN);
            list->dirty = 1;
        }
    }

    printf("结束时间 [%s]：", show_empty(item->end_time));
    if (fgets(input, sizeof(input), stdin) != NULL) {
        trim_spaces(input);
        if (input[0] != '\0') {
            if (!parse_datetime(input, NULL, 0)) {
                print_error("结束时间格式错误。");
                wait_enter();
                return;
            }

            safe_copy(item->end_time, input, MAX_LEN);
            list->dirty = 1;
        }
    }

    time_t start_time = 0;
    time_t end_time = 0;
    parse_datetime(item->start_time, &start_time, 0);
    parse_datetime(item->end_time, &end_time, 0);

    if (difftime(end_time, start_time) < 0) {
        print_error("结束时间不能早于开始时间。");
        wait_enter();
        return;
    }

    printf("地点 [%s]：", show_empty(item->location));
    if (fgets(input, sizeof(input), stdin) != NULL) {
        trim_spaces(input);

        if (strcmp(input, "-") == 0) {
            item->location[0] = '\0';
            list->dirty = 1;
        } else if (input[0] != '\0') {
            sanitize_field(input);
            safe_copy(item->location, input, MAX_LEN);
            list->dirty = 1;
        }
    }

    printf("备注 [%s]：", show_empty(item->note));
    if (fgets(input, sizeof(input), stdin) != NULL) {
        trim_spaces(input);

        if (strcmp(input, "-") == 0) {
            item->note[0] = '\0';
            list->dirty = 1;
        } else if (input[0] != '\0') {
            sanitize_field(input);
            safe_copy(item->note, input, MAX_LEN);
            list->dirty = 1;
        }
    }

    if (list->dirty) {
        get_now_string(item->updated_at, MAX_LEN);
    }

    if (save_if_dirty(data_file, list)) {
        print_success("日程修改成功。");
        print_schedule_detail(item);
    }

    wait_enter();
}

static void delete_schedule_ui(const char *data_file, ScheduleList *list, int index) {
    clear_screen();
    print_title("删除日程");

    print_warning("即将删除以下日程：");
    print_schedule_detail(&list->items[index]);

    char confirm[MAX_LEN];
    input_line("确认删除？输入 y 确认：", confirm, MAX_LEN);

    if (strcmp(confirm, "y") != 0 && strcmp(confirm, "Y") != 0) {
        print_warning("已取消删除。");
        wait_enter();
        return;
    }

    if (!list_remove_at(list, (size_t)index)) {
        print_error("删除失败。");
        wait_enter();
        return;
    }

    if (save_if_dirty(data_file, list)) {
        print_success("删除成功。");
    }

    wait_enter();
}

static void toggle_status_ui(const char *data_file, ScheduleList *list, int index) {
    Schedule *item = &list->items[index];

    if (strcmp(item->status, "已完成") == 0) {
        safe_copy(item->status, "未完成", MAX_LEN);
    } else {
        safe_copy(item->status, "已完成", MAX_LEN);
    }

    get_now_string(item->updated_at, MAX_LEN);
    list->dirty = 1;

    if (save_if_dirty(data_file, list)) {
        print_success("状态已切换。");
        print_schedule_detail(item);
    }

    wait_enter();
}

static void detail_manage_menu(const char *data_file, ScheduleList *list, int id) {
    while (1) {
        int index = list_find_index_by_id(list, id);

        if (index < 0) {
            print_error("该日程不存在，可能已经被删除。");
            wait_enter();
            return;
        }

        clear_screen();
        print_title("日程详情");
        print_schedule_detail(&list->items[index]);

        printf("\n");
        printf("1. 修改此日程\n");
        printf("2. 删除此日程\n");

        if (strcmp(list->items[index].status, "已完成") == 0) {
            printf("3. 标记为未完成\n");
        } else {
            printf("3. 标记为已完成\n");
        }

        printf("0. 返回\n");

        char choice[MAX_LEN];
        input_line("\n请选择操作：", choice, MAX_LEN);

        if (strcmp(choice, "1") == 0) {
            modify_schedule_ui(data_file, list, index);
        } else if (strcmp(choice, "2") == 0) {
            delete_schedule_ui(data_file, list, index);
            return;
        } else if (strcmp(choice, "3") == 0) {
            toggle_status_ui(data_file, list, index);
        } else if (strcmp(choice, "0") == 0) {
            return;
        } else {
            print_error("无效选项，请重新输入。");
            wait_enter();
        }
    }
}

static void open_detail_by_id_prompt(const char *data_file, ScheduleList *list) {
    if (list->size == 0) {
        print_warning("暂无日程。");
        wait_enter();
        return;
    }

    int id = 0;
    if (!prompt_id("\n请输入要查看详情/管理的日程 ID：", &id)) {
        wait_enter();
        return;
    }

    if (list_find_index_by_id(list, id) < 0) {
        print_error("没有找到该 ID 的日程。");
        wait_enter();
        return;
    }

    detail_manage_menu(data_file, list, id);
}

static void query_all(const char *data_file, ScheduleList *list) {
    clear_screen();
    print_title("全部日程");

    if (list->size == 0) {
        print_warning("暂无日程。");
        wait_enter();
        return;
    }

    list_sort_by_start_time(list);

    int indices[MAX_RESULT_COUNT];
    size_t result_count = 0;

    for (size_t i = 0; i < list->size && result_count < MAX_RESULT_COUNT; i++) {
        indices[result_count++] = (int)i;
    }

    show_result_list(list, indices, result_count);
    open_detail_by_id_prompt(data_file, list);
}

static void query_keyword(const char *data_file, ScheduleList *list) {
    clear_screen();
    print_title("按关键词查询日程");

    char keyword[MAX_LEN];
    input_required("请输入关键词：", keyword, MAX_LEN);

    list_sort_by_start_time(list);

    int indices[MAX_RESULT_COUNT];
    size_t result_count = 0;

    for (size_t i = 0; i < list->size && result_count < MAX_RESULT_COUNT; i++) {
        Schedule *item = &list->items[i];

        if (strstr(item->title, keyword) != NULL ||
            strstr(item->start_time, keyword) != NULL ||
            strstr(item->end_time, keyword) != NULL ||
            strstr(item->location, keyword) != NULL ||
            strstr(item->note, keyword) != NULL ||
            strstr(item->status, keyword) != NULL) {
            indices[result_count++] = (int)i;
        }
    }

    show_result_list(list, indices, result_count);

    if (result_count > 0) {
        open_detail_by_id_prompt(data_file, list);
    } else {
        wait_enter();
    }
}

static void query_date_range(const char *data_file, ScheduleList *list) {
    clear_screen();
    print_title("按日期范围查询日程");

    char start_text[MAX_LEN];
    char end_text[MAX_LEN];

    input_line("请输入起始日期，可留空，例如 2026-06-01：", start_text, MAX_LEN);
    input_line("请输入结束日期，可留空，例如 2026-06-30：", end_text, MAX_LEN);

    if (start_text[0] == '\0' && end_text[0] == '\0') {
        print_error("起始日期和结束日期不能同时为空。");
        wait_enter();
        return;
    }

    int has_start = start_text[0] != '\0';
    int has_end = end_text[0] != '\0';
    time_t start_time = 0;
    time_t end_time = 0;

    if (has_start && !parse_datetime(start_text, &start_time, 0)) {
        print_error("起始日期格式错误。");
        wait_enter();
        return;
    }

    if (has_end && !parse_datetime(end_text, &end_time, 1)) {
        print_error("结束日期格式错误。");
        wait_enter();
        return;
    }

    if (has_start && has_end && difftime(end_time, start_time) < 0) {
        print_error("结束日期不能早于起始日期。");
        wait_enter();
        return;
    }

    list_sort_by_start_time(list);

    int indices[MAX_RESULT_COUNT];
    size_t result_count = 0;

    for (size_t i = 0; i < list->size && result_count < MAX_RESULT_COUNT; i++) {
        Schedule *item = &list->items[i];
        time_t item_start = 0;

        if (!parse_datetime(item->start_time, &item_start, 0)) {
            continue;
        }

        if (has_start && difftime(item_start, start_time) < 0) {
            continue;
        }

        if (has_end && difftime(item_start, end_time) > 0) {
            continue;
        }

        indices[result_count++] = (int)i;
    }

    show_result_list(list, indices, result_count);

    if (result_count > 0) {
        open_detail_by_id_prompt(data_file, list);
    } else {
        wait_enter();
    }
}

static void query_upcoming(const char *data_file, ScheduleList *list) {
    clear_screen();
    print_title("未来未完成日程");

    list_sort_by_start_time(list);

    time_t now = time(NULL);
    int indices[MAX_RESULT_COUNT];
    size_t result_count = 0;

    for (size_t i = 0; i < list->size && result_count < MAX_RESULT_COUNT; i++) {
        Schedule *item = &list->items[i];
        time_t item_start = 0;

        if (!parse_datetime(item->start_time, &item_start, 0)) {
            continue;
        }

        if (difftime(item_start, now) >= 0 &&
            strcmp(item->status, "已完成") != 0) {
            indices[result_count++] = (int)i;
        }
    }

    show_result_list(list, indices, result_count);

    if (result_count > 0) {
        open_detail_by_id_prompt(data_file, list);
    } else {
        wait_enter();
    }
}

static void query_menu(const char *data_file, ScheduleList *list) {
    while (1) {
        clear_screen();
        print_title("查询日程");

        printf("当前日程数：%zu\n\n", list->size);
        printf("1. 查看全部日程\n");
        printf("2. 按关键词查询\n");
        printf("3. 按日期范围查询\n");
        printf("4. 查看未来未完成日程\n");
        printf("5. 按 ID 直接查看详情/管理\n");
        printf("0. 返回主菜单\n");

        char choice[MAX_LEN];
        input_line("\n请选择操作：", choice, MAX_LEN);

        if (strcmp(choice, "1") == 0) {
            query_all(data_file, list);
        } else if (strcmp(choice, "2") == 0) {
            query_keyword(data_file, list);
        } else if (strcmp(choice, "3") == 0) {
            query_date_range(data_file, list);
        } else if (strcmp(choice, "4") == 0) {
            query_upcoming(data_file, list);
        } else if (strcmp(choice, "5") == 0) {
            clear_screen();
            print_title("按 ID 查看详情/管理");
            show_brief_list(list);
            open_detail_by_id_prompt(data_file, list);
        } else if (strcmp(choice, "0") == 0) {
            return;
        } else {
            print_error("无效选项，请重新输入。");
            wait_enter();
        }
    }
}

static void show_raw_file(const char *data_file) {
    clear_screen();
    print_title("查看原始数据文件");

    FILE *fp = fopen(data_file, "r");
    if (fp == NULL) {
        print_warning("数据文件尚未创建。");
        wait_enter();
        return;
    }

    char line[LINE_LEN];
    int empty = 1;

    while (fgets(line, sizeof(line), fp) != NULL) {
        printf("%s", line);
        empty = 0;
    }

    if (empty) {
        print_warning("数据文件为空。");
    }

    fclose(fp);
    wait_enter();
}

void run_app(const char *data_file) {
    ScheduleList list;
    list_init(&list);

    if (!load_schedules(data_file, &list)) {
        print_error("加载数据失败。");
        list_free(&list);
        return;
    }

    while (1) {
        clear_screen();
        print_title("交互式日程管理系统");

        printf(C_DIM "数据文件：%s\n" C_RESET, data_file);
        printf(C_DIM "当前日程数：%zu\n\n" C_RESET, list.size);

        printf("1. 新建日程\n");
        printf("2. 查询日程\n");
        printf("3. 查看原始数据文件\n");
        printf("0. 退出系统\n");

        char choice[MAX_LEN];
        input_line("\n请选择操作：", choice, MAX_LEN);

        if (strcmp(choice, "1") == 0) {
            add_schedule_ui(data_file, &list);
        } else if (strcmp(choice, "2") == 0) {
            query_menu(data_file, &list);
        } else if (strcmp(choice, "3") == 0) {
            show_raw_file(data_file);
        } else if (strcmp(choice, "0") == 0) {
            save_if_dirty(data_file, &list);
            clear_screen();
            print_success("已退出日程管理系统。");
            break;
        } else {
            print_error("无效选项，请重新输入。");
            wait_enter();
        }
    }

    list_free(&list);
}
