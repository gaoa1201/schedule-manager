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

static void print_cancel_hint(void) {
    printf(C_DIM "提示：按 Ctrl+Z 可取消当前操作并返回上级菜单。\n\n" C_RESET);
}

static int input_line_or_cancel(const char *prompt, char *buffer, size_t size) {
    input_line(prompt, buffer, size);
    return !input_cancel_requested();
}

static int input_required_or_cancel(const char *prompt, char *buffer, size_t size) {
    while (1) {
        if (!input_line_or_cancel(prompt, buffer, size)) {
            return 0;
        }

        if (strlen(buffer) > 0) {
            return 1;
        }

        printf("输入不能为空，请重新输入。\n");
    }
}

static int input_datetime_or_cancel(const char *prompt, char *buffer, size_t size) {
    while (1) {
        if (!input_required_or_cancel(prompt, buffer, size)) {
            return 0;
        }

        if (parse_datetime(buffer, NULL, 0)) {
            return 1;
        }

        printf("时间格式错误，请输入 YYYY-MM-DD 或 YYYY-MM-DD HH:MM。\n");
    }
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
    printf(C_DIM "[%d]" C_RESET " %s | %s ~ %s | ",
           item->id,
           show_empty(item->title),
           show_empty(item->start_time),
           show_empty(item->end_time));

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

static int prompt_id(const char *prompt, int *out_id) {
    char buffer[MAX_LEN];

    if (!input_required_or_cancel(prompt, buffer, MAX_LEN)) {
        return -1;
    }

    if (sscanf(buffer, "%d", out_id) != 1 || *out_id <= 0) {
        print_error("ID 必须是正整数。");
        return 0;
    }

    return 1;
}

static void add_schedule_ui(const char *data_file, ScheduleList *list) {
    clear_screen();
    print_title("新建日程");
    print_cancel_hint();

    Schedule item;
    memset(&item, 0, sizeof(item));

    item.id = list_next_id(list);

    if (!input_required_or_cancel("请输入标题：", item.title, MAX_LEN)) {
        return;
    }

    if (!input_datetime_or_cancel("请输入开始时间，例如 2026-06-05 14:00：", item.start_time, MAX_LEN)) {
        return;
    }

    time_t start_time = 0;
    parse_datetime(item.start_time, &start_time, 0);

    char duration_text[MAX_LEN];
    if (!input_line_or_cancel("请输入持续时间，单位为分钟；直接回车则手动输入结束时间，例如 0、30、90：", duration_text, MAX_LEN)) {
        return;
    }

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
        if (!input_datetime_or_cancel("请输入结束时间，例如 2026-06-05 16:00：", item.end_time, MAX_LEN)) {
            return;
        }
    }

    if (!input_line_or_cancel("请输入地点，可留空：", item.location, MAX_LEN)) {
        return;
    }

    if (!input_line_or_cancel("请输入备注，可留空：", item.note, MAX_LEN)) {
        return;
    }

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
        print_schedule_brief(&list->items[indices[i]]);
    }
}

static void modify_schedule_ui(const char *data_file, ScheduleList *list, int index) {
    clear_screen();
    print_title("修改日程");
    print_cancel_hint();

    Schedule *item = &list->items[index];
    Schedule updated = *item;
    int changed = 0;

    printf("当前日程：\n");
    print_schedule_detail(item);

    printf("\n直接回车表示保持原内容不变。地点或备注输入 - 表示清空。\n\n");

    char input[MAX_LEN];
    char prompt[MAX_LEN * 2];

    snprintf(prompt, sizeof(prompt), "标题 [%s]：", show_empty(updated.title));
    if (!input_line_or_cancel(prompt, input, MAX_LEN)) {
        return;
    }
    if (input[0] != '\0') {
        sanitize_field(input);
        if (strcmp(updated.title, input) != 0) {
            safe_copy(updated.title, input, MAX_LEN);
            changed = 1;
        }
    }

    snprintf(prompt, sizeof(prompt), "开始时间 [%s]：", show_empty(updated.start_time));
    if (!input_line_or_cancel(prompt, input, MAX_LEN)) {
        return;
    }
    if (input[0] != '\0') {
        if (!parse_datetime(input, NULL, 0)) {
            print_error("开始时间格式错误。");
            wait_enter();
            return;
        }

        if (strcmp(updated.start_time, input) != 0) {
            safe_copy(updated.start_time, input, MAX_LEN);
            changed = 1;
        }
    }

    snprintf(prompt, sizeof(prompt), "结束时间 [%s]：", show_empty(updated.end_time));
    if (!input_line_or_cancel(prompt, input, MAX_LEN)) {
        return;
    }
    if (input[0] != '\0') {
        if (!parse_datetime(input, NULL, 0)) {
            print_error("结束时间格式错误。");
            wait_enter();
            return;
        }

        if (strcmp(updated.end_time, input) != 0) {
            safe_copy(updated.end_time, input, MAX_LEN);
            changed = 1;
        }
    }

    time_t start_time = 0;
    time_t end_time = 0;
    parse_datetime(updated.start_time, &start_time, 0);
    parse_datetime(updated.end_time, &end_time, 0);

    if (difftime(end_time, start_time) < 0) {
        print_error("结束时间不能早于开始时间。");
        wait_enter();
        return;
    }

    snprintf(prompt, sizeof(prompt), "地点 [%s]：", show_empty(updated.location));
    if (!input_line_or_cancel(prompt, input, MAX_LEN)) {
        return;
    }
    if (strcmp(input, "-") == 0) {
        if (updated.location[0] != '\0') {
            updated.location[0] = '\0';
            changed = 1;
        }
    } else if (input[0] != '\0') {
        sanitize_field(input);
        if (strcmp(updated.location, input) != 0) {
            safe_copy(updated.location, input, MAX_LEN);
            changed = 1;
        }
    }

    snprintf(prompt, sizeof(prompt), "备注 [%s]：", show_empty(updated.note));
    if (!input_line_or_cancel(prompt, input, MAX_LEN)) {
        return;
    }
    if (strcmp(input, "-") == 0) {
        if (updated.note[0] != '\0') {
            updated.note[0] = '\0';
            changed = 1;
        }
    } else if (input[0] != '\0') {
        sanitize_field(input);
        if (strcmp(updated.note, input) != 0) {
            safe_copy(updated.note, input, MAX_LEN);
            changed = 1;
        }
    }

    if (!changed) {
        print_warning("没有修改内容。");
        wait_enter();
        return;
    }

    get_now_string(updated.updated_at, MAX_LEN);
    *item = updated;
    list->dirty = 1;

    if (save_if_dirty(data_file, list)) {
        print_success("日程修改成功。");
        print_schedule_detail(item);
    }

    wait_enter();
}

static void delete_schedule_ui(const char *data_file, ScheduleList *list, int index) {
    clear_screen();
    print_title("删除日程");
    print_cancel_hint();

    print_warning("即将删除以下日程：");
    print_schedule_detail(&list->items[index]);

    char confirm[MAX_LEN];
    if (!input_line_or_cancel("确认删除？输入 y 确认：", confirm, MAX_LEN)) {
        return;
    }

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
        print_cancel_hint();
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
        if (!input_line_or_cancel("\n请选择操作：", choice, MAX_LEN)) {
            return;
        }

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
    int prompt_result = prompt_id("\n请输入要查看详情/管理的日程 ID：", &id);

    if (prompt_result < 0) {
        return;
    }

    if (prompt_result == 0) {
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
    print_cancel_hint();

    if (list->size == 0) {
        print_warning("暂无日程。");
        wait_enter();
        return;
    }

    list_sort_by_start_time(list);

    int indices[MAX_RESULT_COUNT] = {0};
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
    print_cancel_hint();

    char keyword[MAX_LEN];
    if (!input_required_or_cancel("请输入关键词：", keyword, MAX_LEN)) {
        return;
    }

    list_sort_by_start_time(list);

    int indices[MAX_RESULT_COUNT] = {0};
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
    print_cancel_hint();

    char start_text[MAX_LEN];
    char end_text[MAX_LEN];

    if (!input_line_or_cancel("请输入起始日期，可留空，例如 2026-06-01：", start_text, MAX_LEN)) {
        return;
    }

    if (!input_line_or_cancel("请输入结束日期，可留空，例如 2026-06-30：", end_text, MAX_LEN)) {
        return;
    }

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

    int indices[MAX_RESULT_COUNT] = {0};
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
    print_cancel_hint();

    list_sort_by_start_time(list);

    time_t now = time(NULL);
    int indices[MAX_RESULT_COUNT] = {0};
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

void run_app(const char *data_file) {
    setup_ctrl_z_cancel();

    ScheduleList list;
    list_init(&list);

    if (!load_schedules(data_file, &list)) {
        print_error("加载数据失败。");
        restore_ctrl_z_cancel();
        list_free(&list);
        return;
    }

    while (1) {
        clear_screen();
        print_title("交互式日程管理系统");

        printf(C_DIM "数据文件：%s\n" C_RESET, data_file);
        printf(C_DIM "当前日程数：%zu\n" C_RESET, list.size);
        printf(C_DIM "提示：按 Ctrl+Z 可取消当前操作；主菜单下不会退出系统。\n\n" C_RESET);

        printf("n. 新建日程\n");
        printf("q. 查看全部日程\n");
        printf("w. 按关键词查询\n");
        printf("e. 按日期范围查询\n");
        printf("r. 查看未来未完成日程\n");
        printf("0. 退出系统\n");

        char choice[MAX_LEN];
        input_line("\n请选择操作：", choice, MAX_LEN);

        if (input_cancel_requested()) {
            print_warning("当前已经是主菜单，无法继续返回。输入 0 可退出系统。");
            wait_enter();
        } else if (strcmp(choice, "n") == 0 || strcmp(choice, "N") == 0) {
            add_schedule_ui(data_file, &list);
        } else if (strcmp(choice, "q") == 0 || strcmp(choice, "Q") == 0) {
            query_all(data_file, &list);
        } else if (strcmp(choice, "w") == 0 || strcmp(choice, "W") == 0) {
            query_keyword(data_file, &list);
        } else if (strcmp(choice, "e") == 0 || strcmp(choice, "E") == 0) {
            query_date_range(data_file, &list);
        } else if (strcmp(choice, "r") == 0 || strcmp(choice, "R") == 0) {
            query_upcoming(data_file, &list);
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

    restore_ctrl_z_cancel();
    list_free(&list);
}
