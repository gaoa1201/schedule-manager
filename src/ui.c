#define _XOPEN_SOURCE_EXTENDED 1

#include "schedule.h"

#include <limits.h>
#include <locale.h>
#include <ncurses.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>
#include <wctype.h>

#define CTRL_KEY(ch) ((ch) & 0x1f)
#define MAX_RESULT_COUNT 4096

#define PAIR_TITLE 1
#define PAIR_SELECTED 2
#define PAIR_HINT 3
#define PAIR_ERROR 4
#define PAIR_SUCCESS 5
#define PAIR_TODO 6
#define PAIR_DONE 7

typedef enum {
    FILTER_ALL = 0,
    FILTER_KEYWORD,
    FILTER_DATE_RANGE,
    FILTER_UPCOMING
} FilterMode;

typedef struct {
    const char *data_file;
    ScheduleList *list;
    int indices[MAX_RESULT_COUNT];
    size_t result_count;
    int selected;
    int top;
    FilterMode filter_mode;
    char keyword[MAX_LEN];
    char range_start[MAX_LEN];
    char range_end[MAX_LEN];
    char message[512];
    int message_is_error;
} UiState;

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

static void ui_set_message(UiState *state, int is_error, const char *fmt, ...) {
    va_list args;

    va_start(args, fmt);
    vsnprintf(state->message, sizeof(state->message), fmt, args);
    va_end(args);

    state->message_is_error = is_error;
}

static void ui_clear_message(UiState *state) {
    state->message[0] = '\0';
    state->message_is_error = 0;
}

static void ncurses_init(void) {
    setlocale(LC_ALL, "");
    initscr();
    raw();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    set_escdelay(25);

    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(PAIR_TITLE, COLOR_BLUE, -1);
        init_pair(PAIR_SELECTED, COLOR_BLACK, COLOR_WHITE);
        init_pair(PAIR_HINT, COLOR_CYAN, -1);
        init_pair(PAIR_ERROR, COLOR_RED, -1);
        init_pair(PAIR_SUCCESS, COLOR_GREEN, -1);
        init_pair(PAIR_TODO, COLOR_YELLOW, -1);
        init_pair(PAIR_DONE, COLOR_GREEN, -1);
    }
}

static void draw_text_limited(int y, int x, const char *text, int width) {
    if (width <= 0 || y < 0 || x < 0) {
        return;
    }

    mvaddnstr(y, x, text == NULL ? "" : text, width);
}

static void draw_status_text(int y, int x, const char *status, int width) {
    if (strcmp(status, "已完成") == 0) {
        attron(COLOR_PAIR(PAIR_DONE));
    } else {
        attron(COLOR_PAIR(PAIR_TODO));
    }

    draw_text_limited(y, x, status, width);

    if (strcmp(status, "已完成") == 0) {
        attroff(COLOR_PAIR(PAIR_DONE));
    } else {
        attroff(COLOR_PAIR(PAIR_TODO));
    }
}


static int utf8_display_width(const char *text) {
    int width = 0;

    if (text == NULL) {
        return 0;
    }

    for (size_t i = 0; text[i] != '\0'; ) {
        unsigned char ch = (unsigned char)text[i];

        if (ch < 0x80) {
            width += 1;
            i += 1;
        } else if ((ch & 0xE0) == 0xC0 && text[i + 1] != '\0') {
            width += 2;
            i += 2;
        } else if ((ch & 0xF0) == 0xE0 && text[i + 1] != '\0' && text[i + 2] != '\0') {
            width += 2;
            i += 3;
        } else if ((ch & 0xF8) == 0xF0 && text[i + 1] != '\0' && text[i + 2] != '\0' && text[i + 3] != '\0') {
            width += 2;
            i += 4;
        } else {
            width += 1;
            i += 1;
        }
    }

    return width;
}

static void draw_top_bar_text(const char *position) {
    int rows = 0;
    int cols = 0;
    char right_text[MAX_LEN + 64];
    int right_width = 0;
    int right_x = 0;

    getmaxyx(stdscr, rows, cols);
    (void)rows;

    if (position == NULL || position[0] == '\0') {
        position = "主界面";
    }

    snprintf(right_text, sizeof(right_text), "%s", position);
    right_width = utf8_display_width(right_text);
    right_x = cols - right_width - 2;

    attron(COLOR_PAIR(PAIR_TITLE) | A_BOLD);
    mvprintw(0, 2, "日程管理系统");

    if (right_x > 20) {
        mvprintw(0, right_x, "%s", right_text);
    }

    attroff(COLOR_PAIR(PAIR_TITLE) | A_BOLD);
}

static const char *main_position_text(const UiState *state) {
    if (state == NULL) {
        return "主界面";
    }

    if (state->filter_mode == FILTER_KEYWORD) {
        return "关键词查询";
    }

    if (state->filter_mode == FILTER_DATE_RANGE) {
        return "日期范围查询";
    }

    if (state->filter_mode == FILTER_UPCOMING) {
        return "未来未完成";
    }

    return "全部日程";
}

static void utf8_pop_last(char *buffer) {
    size_t len = strlen(buffer);

    if (len == 0) {
        return;
    }

    len--;

    while (len > 0 && (((unsigned char)buffer[len] & 0xC0) == 0x80)) {
        len--;
    }

    buffer[len] = '\0';
}

static int utf8_append_wchar(char *buffer, size_t size, wchar_t value) {
    char tmp[MB_LEN_MAX];
    mbstate_t state;
    size_t len = strlen(buffer);
    size_t converted = 0;

    memset(&state, 0, sizeof(state));
    converted = wcrtomb(tmp, value, &state);

    if (converted == (size_t)-1 || converted == 0) {
        return 0;
    }

    if (len + converted >= size) {
        return 0;
    }

    memcpy(buffer + len, tmp, converted);
    buffer[len + converted] = '\0';
    return 1;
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

static int schedule_matches_keyword(const Schedule *item, const char *keyword) {
    return strstr(item->title, keyword) != NULL ||
           strstr(item->start_time, keyword) != NULL ||
           strstr(item->end_time, keyword) != NULL ||
           strstr(item->location, keyword) != NULL ||
           strstr(item->note, keyword) != NULL ||
           strstr(item->status, keyword) != NULL;
}

static void rebuild_results(UiState *state) {
    time_t range_start = 0;
    time_t range_end = 0;
    time_t now = time(NULL);
    int has_start = state->range_start[0] != '\0';
    int has_end = state->range_end[0] != '\0';

    state->result_count = 0;
    list_sort_by_start_time(state->list);

    if (state->filter_mode == FILTER_DATE_RANGE) {
        if (has_start) {
            parse_datetime(state->range_start, &range_start, 0);
        }

        if (has_end) {
            parse_datetime(state->range_end, &range_end, 1);
        }
    }

    for (size_t i = 0; i < state->list->size && state->result_count < MAX_RESULT_COUNT; i++) {
        Schedule *item = &state->list->items[i];
        int matched = 1;

        if (state->filter_mode == FILTER_KEYWORD) {
            matched = schedule_matches_keyword(item, state->keyword);
        } else if (state->filter_mode == FILTER_DATE_RANGE) {
            time_t item_start = 0;

            matched = parse_datetime(item->start_time, &item_start, 0);

            if (matched && has_start && difftime(item_start, range_start) < 0) {
                matched = 0;
            }

            if (matched && has_end && difftime(item_start, range_end) > 0) {
                matched = 0;
            }
        } else if (state->filter_mode == FILTER_UPCOMING) {
            time_t item_start = 0;

            matched = parse_datetime(item->start_time, &item_start, 0) &&
                      difftime(item_start, now) >= 0 &&
                      strcmp(item->status, "已完成") != 0;
        }

        if (matched) {
            state->indices[state->result_count++] = (int)i;
        }
    }

    if (state->result_count == 0) {
        state->selected = -1;
        state->top = 0;
        return;
    }

    if (state->selected < 0) {
        state->selected = 0;
    }

    if ((size_t)state->selected >= state->result_count) {
        state->selected = (int)state->result_count - 1;
    }

    if (state->top < 0) {
        state->top = 0;
    }

    if (state->top > state->selected) {
        state->top = state->selected;
    }
}

static int current_list_index(const UiState *state) {
    if (state->selected < 0 || (size_t)state->selected >= state->result_count) {
        return -1;
    }

    return state->indices[state->selected];
}



static void draw_main_screen(UiState *state) {
    int rows = 0;
    int cols = 0;
    int header_y = 2;
    int table_top = 3;
    int help_top = 0;
    int visible_rows = 0;

    const int x_mark = 1;
    const int x_id = 3;
    const int x_title = 9;
    const int x_start = 36;
    const int x_end = 58;
    const int x_status = 80;

    getmaxyx(stdscr, rows, cols);
    erase();

    if (rows < 12 || cols < 96) {
        attron(COLOR_PAIR(PAIR_ERROR) | A_BOLD);
        mvprintw(0, 0, "终端窗口太小，请放大到至少 96x12。当前：%dx%d", cols, rows);
        attroff(COLOR_PAIR(PAIR_ERROR) | A_BOLD);
        refresh();
        return;
    }

    draw_top_bar_text(main_position_text(state));

    mvhline(header_y - 1, 0, '-', cols);
    attron(A_BOLD);
    mvprintw(header_y, x_mark, " ");
    mvprintw(header_y, x_id, "ID");
    mvprintw(header_y, x_title, "标题");
    mvprintw(header_y, x_start, "开始时间");
    mvprintw(header_y, x_end, "结束时间");
    mvprintw(header_y, x_status, "状态");
    attroff(A_BOLD);
    mvhline(header_y + 1, 0, '-', cols);

    help_top = rows - 5;
    visible_rows = help_top - table_top;

    if (visible_rows < 1) {
        visible_rows = 1;
    }

    if (state->selected >= 0) {
        if (state->selected < state->top) {
            state->top = state->selected;
        }

        if (state->selected >= state->top + visible_rows) {
            state->top = state->selected - visible_rows + 1;
        }
    }

    for (int line = 0; line < visible_rows; line++) {
        int result_pos = state->top + line;
        int y = table_top + line;

        move(y, 0);
        clrtoeol();

        if ((size_t)result_pos >= state->result_count) {
            continue;
        }

        Schedule *item = &state->list->items[state->indices[result_pos]];

        if (result_pos == state->selected) {
            attron(COLOR_PAIR(PAIR_SUCCESS) | A_BOLD);
            mvaddch(y, x_mark, '*');
            attroff(COLOR_PAIR(PAIR_SUCCESS) | A_BOLD);
        }

        mvprintw(y, x_id, "%-4d", item->id);
        draw_text_limited(y, x_title, show_empty(item->title), x_start - x_title - 2);
        draw_text_limited(y, x_start, show_empty(item->start_time), x_end - x_start - 2);
        draw_text_limited(y, x_end, show_empty(item->end_time), x_status - x_end - 2);
        draw_status_text(y, x_status, show_empty(item->status), cols - x_status - 1);
    }

    mvhline(help_top - 1, 0, '-', cols);

    attron(A_REVERSE);
    mvhline(help_top, 0, ' ', cols);
    mvhline(help_top + 1, 0, ' ', cols);
    mvhline(help_top + 2, 0, ' ', cols);

    mvprintw(help_top,      2, "^N 新建");
    mvprintw(help_top,     18, "^F 搜索");
    mvprintw(help_top,     34, "^R 范围");
    mvprintw(help_top,     50, "^U 未来");
    mvprintw(help_top,     66, "^A 全部");

    mvprintw(help_top + 1,  2, "^E 编辑");
    mvprintw(help_top + 1, 18, "^D 删除");
    mvprintw(help_top + 1, 34, "^T 状态");
    mvprintw(help_top + 1, 50, "^S 保存");
    mvprintw(help_top + 1, 66, "^X 退出");

    mvprintw(help_top + 2,  2, "Enter 查看");
    mvprintw(help_top + 2, 18, "↑↓ 移动");
    mvprintw(help_top + 2, 34, "PgUp/PgDn");
    mvprintw(help_top + 2, 50, "^Z 返回");
    attroff(A_REVERSE);

    refresh();
}

static void draw_modal_box(const char *title, int *top, int *left, int *height, int *width) {
    int rows = 0;
    int cols = 0;

    getmaxyx(stdscr, rows, cols);

    *height = rows < 18 ? rows - 2 : 12;
    *width = cols < 90 ? cols - 4 : 78;

    if (*height < 8) {
        *height = 8;
    }

    if (*width < 50) {
        *width = 50;
    }

    *top = (rows - *height) / 2;
    *left = (cols - *width) / 2;

    erase();
    draw_top_bar_text(title);

    for (int y = *top + 1; y < *top + *height - 1; y++) {
        mvhline(y, *left + 1, ' ', *width - 2);
    }

    mvhline(*top, *left, ACS_HLINE, *width);
    mvvline(*top, *left, ACS_VLINE, *height);
    mvvline(*top, *left + *width - 1, ACS_VLINE, *height);
    mvhline(*top + *height - 1, *left, ACS_HLINE, *width);

    mvaddch(*top, *left, ACS_ULCORNER);
    mvaddch(*top, *left + *width - 1, ACS_URCORNER);
    mvaddch(*top + *height - 1, *left, ACS_LLCORNER);
    mvaddch(*top + *height - 1, *left + *width - 1, ACS_LRCORNER);

    attron(A_BOLD);
    mvprintw(*top, *left + 2, " %s ", title);
    attroff(A_BOLD);
}

static int input_text_modal(const char *title,
                            const char *label,
                            char *buffer,
                            size_t size,
                            const char *initial,
                            int allow_empty,
                            int validate_datetime,
                            int end_of_day) {
    char error[256] = "";

    if (initial == NULL) {
        buffer[0] = '\0';
    } else if (buffer != initial) {
        safe_copy(buffer, initial, size);
    }

    while (1) {
        int top = 0;
        int left = 0;
        int height = 0;
        int width = 0;
        int input_y = 0;
        int input_x = 0;
        int input_width = 0;

        draw_modal_box(title, &top, &left, &height, &width);

        mvprintw(top + 2, left + 3, "%s", label);
        input_y = top + 4;
        input_x = left + 3;
        input_width = width - 6;

        mvhline(input_y, input_x, ' ', input_width);
        attron(A_REVERSE);
        draw_text_limited(input_y, input_x, buffer, input_width);
        attroff(A_REVERSE);

        if (error[0] != '\0') {
            attron(COLOR_PAIR(PAIR_ERROR) | A_BOLD);
            draw_text_limited(top + height - 4, left + 3, error, width - 6);
            attroff(COLOR_PAIR(PAIR_ERROR) | A_BOLD);
        }

        attron(COLOR_PAIR(PAIR_HINT));
        mvprintw(top + height - 2, left + 3, "Enter确认 Backspace删除 Ctrl+Z取消/返回");
        attroff(COLOR_PAIR(PAIR_HINT));

        curs_set(1);
        move(input_y, input_x + (int)strlen(buffer));
        refresh();

        while (1) {
            wint_t wch = 0;
            int rc = get_wch(&wch);

            if (rc == ERR) {
                continue;
            }

            error[0] = '\0';

            if (rc == KEY_CODE_YES) {
                if ((int)wch == KEY_BACKSPACE || (int)wch == KEY_DC) {
                    utf8_pop_last(buffer);
                    break;
                }

                if ((int)wch == KEY_RESIZE) {
                    break;
                }

                continue;
            }

            if (wch == CTRL_KEY('Z') || wch == 27) {
                curs_set(0);
                return 0;
            }

            if (wch == '\n' || wch == '\r') {
                trim_spaces(buffer);

                if (!allow_empty && buffer[0] == '\0') {
                    snprintf(error, sizeof(error), "该项不能为空。");
                    break;
                }

                if (validate_datetime && buffer[0] != '\0' && !parse_datetime(buffer, NULL, end_of_day)) {
                    snprintf(error, sizeof(error), "时间格式错误，请输入 YYYY-MM-DD 或 YYYY-MM-DD HH:MM。");
                    break;
                }

                curs_set(0);
                return 1;
            }

            if (wch == 8 || wch == 127) {
                utf8_pop_last(buffer);
                break;
            }

            if (iswprint((wint_t)wch)) {
                if (!utf8_append_wchar(buffer, size, (wchar_t)wch)) {
                    snprintf(error, sizeof(error), "输入内容过长。");
                }

                break;
            }
        }
    }
}

static int confirm_modal(const char *title, const char *message, const char *hint) {
    while (1) {
        int top = 0;
        int left = 0;
        int height = 0;
        int width = 0;
        int ch = 0;

        draw_modal_box(title, &top, &left, &height, &width);
        draw_text_limited(top + 3, left + 3, message, width - 6);

        attron(COLOR_PAIR(PAIR_HINT));
        draw_text_limited(top + height - 2, left + 3, hint, width - 6);
        attroff(COLOR_PAIR(PAIR_HINT));

        refresh();

        ch = getch();

        if (ch == CTRL_KEY('Z') || ch == 27 || ch == 'c' || ch == 'C' || ch == 'n' || ch == 'N') {
            return 0;
        }

        if (ch == 'y' || ch == 'Y' || ch == '\n' || ch == '\r') {
            return 1;
        }
    }
}

static void draw_detail_screen(const Schedule *item) {
    int rows = 0;
    int cols = 0;
    int y = 3;

    getmaxyx(stdscr, rows, cols);
    erase();

    draw_top_bar_text("日程详情");

    mvhline(1, 0, '-', cols);

    mvprintw(y++, 3, "ID       ：%d", item->id);
    mvprintw(y++, 3, "标题     ：%s", show_empty(item->title));
    mvprintw(y++, 3, "开始时间 ：%s", show_empty(item->start_time));
    mvprintw(y++, 3, "结束时间 ：%s", show_empty(item->end_time));
    mvprintw(y++, 3, "地点     ：%s", show_empty(item->location));
    mvprintw(y++, 3, "状态     ：%s", show_empty(item->status));
    mvprintw(y++, 3, "创建时间 ：%s", show_empty(item->created_at));
    mvprintw(y++, 3, "修改时间 ：%s", show_empty(item->updated_at));
    y++;

    mvprintw(y++, 3, "备注：");
    draw_text_limited(y++, 5, show_empty(item->note), cols - 10);

    mvhline(rows - 4, 0, '-', cols);

    attron(COLOR_PAIR(PAIR_HINT));
    mvprintw(rows - 3, 2, "^E 编辑");
    mvprintw(rows - 3, 16, "^D 删除");
    mvprintw(rows - 3, 30, "^T 切换状态");

    mvprintw(rows - 2, 2, "^Z 返回");
    mvprintw(rows - 2, 16, "Enter 返回");
    attroff(COLOR_PAIR(PAIR_HINT));

    refresh();
}

static int add_schedule_form(UiState *state) {
    Schedule item;
    char duration_text[MAX_LEN];
    time_t start_time = 0;
    time_t end_time = 0;

    memset(&item, 0, sizeof(item));
    item.id = list_next_id(state->list);

    if (!input_text_modal("新建日程", "标题：", item.title, MAX_LEN, "", 0, 0, 0)) {
        ui_set_message(state, 0, "已取消新建日程。");
        return 0;
    }

    if (!input_text_modal("新建日程", "开始时间，例如 2026-06-05 14:00：", item.start_time, MAX_LEN, "", 0, 1, 0)) {
        ui_set_message(state, 0, "已取消新建日程。");
        return 0;
    }

    parse_datetime(item.start_time, &start_time, 0);

    if (!input_text_modal("新建日程", "持续时间，单位分钟；留空则手动输入结束时间：", duration_text, MAX_LEN, "", 1, 0, 0)) {
        ui_set_message(state, 0, "已取消新建日程。");
        return 0;
    }

    trim_spaces(duration_text);

    if (duration_text[0] != '\0') {
        long duration_minutes = 0;

        if (!parse_duration_minutes(duration_text, &duration_minutes)) {
            ui_set_message(state, 1, "持续时间格式错误，新建已取消。");
            return 0;
        }

        if (duration_minutes > LONG_MAX / 60) {
            ui_set_message(state, 1, "持续时间过大，新建已取消。");
            return 0;
        }

        if (!format_datetime(start_time + duration_minutes * 60, item.end_time, MAX_LEN)) {
            ui_set_message(state, 1, "结束时间计算失败，新建已取消。");
            return 0;
        }
    } else {
        if (!input_text_modal("新建日程", "结束时间，例如 2026-06-05 16:00：", item.end_time, MAX_LEN, "", 0, 1, 0)) {
            ui_set_message(state, 0, "已取消新建日程。");
            return 0;
        }
    }

    parse_datetime(item.end_time, &end_time, 0);

    if (difftime(end_time, start_time) < 0) {
        ui_set_message(state, 1, "结束时间不能早于开始时间，新建已取消。");
        return 0;
    }

    if (!input_text_modal("新建日程", "地点，可留空：", item.location, MAX_LEN, "", 1, 0, 0)) {
        ui_set_message(state, 0, "已取消新建日程。");
        return 0;
    }

    if (!input_text_modal("新建日程", "备注，可留空：", item.note, MAX_LEN, "", 1, 0, 0)) {
        ui_set_message(state, 0, "已取消新建日程。");
        return 0;
    }

    safe_copy(item.status, "未完成", MAX_LEN);
    get_now_string(item.created_at, MAX_LEN);
    safe_copy(item.updated_at, item.created_at, MAX_LEN);

    sanitize_field(item.title);
    sanitize_field(item.location);
    sanitize_field(item.note);

    if (!list_append(state->list, &item)) {
        ui_set_message(state, 1, "内存不足，无法添加日程。");
        return 0;
    }

    if (save_if_dirty(state->data_file, state->list)) {
        ui_set_message(state, 0, "日程已创建并保存：%s", item.title);
    } else {
        ui_set_message(state, 1, "日程已创建，但保存失败。请按 Ctrl+S 重试。");
    }

    return 1;
}

static int edit_schedule_form(UiState *state, int index) {
    Schedule updated;
    time_t start_time = 0;
    time_t end_time = 0;

    if (index < 0 || (size_t)index >= state->list->size) {
        ui_set_message(state, 1, "没有选中的日程。");
        return 0;
    }

    updated = state->list->items[index];

    if (!input_text_modal("修改日程", "标题：", updated.title, MAX_LEN, updated.title, 0, 0, 0)) {
        ui_set_message(state, 0, "已取消修改。");
        return 0;
    }

    if (!input_text_modal("修改日程", "开始时间：", updated.start_time, MAX_LEN, updated.start_time, 0, 1, 0)) {
        ui_set_message(state, 0, "已取消修改。");
        return 0;
    }

    if (!input_text_modal("修改日程", "结束时间：", updated.end_time, MAX_LEN, updated.end_time, 0, 1, 0)) {
        ui_set_message(state, 0, "已取消修改。");
        return 0;
    }

    parse_datetime(updated.start_time, &start_time, 0);
    parse_datetime(updated.end_time, &end_time, 0);

    if (difftime(end_time, start_time) < 0) {
        ui_set_message(state, 1, "结束时间不能早于开始时间，修改已取消。");
        return 0;
    }

    if (!input_text_modal("修改日程", "地点，可留空：", updated.location, MAX_LEN, updated.location, 1, 0, 0)) {
        ui_set_message(state, 0, "已取消修改。");
        return 0;
    }

    if (!input_text_modal("修改日程", "备注，可留空：", updated.note, MAX_LEN, updated.note, 1, 0, 0)) {
        ui_set_message(state, 0, "已取消修改。");
        return 0;
    }

    sanitize_field(updated.title);
    sanitize_field(updated.location);
    sanitize_field(updated.note);
    get_now_string(updated.updated_at, MAX_LEN);

    state->list->items[index] = updated;
    state->list->dirty = 1;

    if (save_if_dirty(state->data_file, state->list)) {
        ui_set_message(state, 0, "日程已修改并保存：%s", updated.title);
    } else {
        ui_set_message(state, 1, "日程已修改，但保存失败。请按 Ctrl+S 重试。");
    }

    return 1;
}

static int delete_selected_schedule(UiState *state, int index) {
    char message[512];

    if (index < 0 || (size_t)index >= state->list->size) {
        ui_set_message(state, 1, "没有选中的日程。");
        return 0;
    }

    snprintf(message, sizeof(message), "确认删除：%s ？", show_empty(state->list->items[index].title));

    if (!confirm_modal("删除日程", message, "Y/Enter确认删除 N/C/Ctrl+Z取消")) {
        ui_set_message(state, 0, "已取消删除。");
        return 0;
    }

    if (!list_remove_at(state->list, (size_t)index)) {
        ui_set_message(state, 1, "删除失败。");
        return 0;
    }

    if (state->selected > 0) {
        state->selected--;
    }

    if (save_if_dirty(state->data_file, state->list)) {
        ui_set_message(state, 0, "删除成功。");
    } else {
        ui_set_message(state, 1, "已删除，但保存失败。请按 Ctrl+S 重试。");
    }

    return 1;
}

static int toggle_selected_status(UiState *state, int index) {
    Schedule *item = NULL;

    if (index < 0 || (size_t)index >= state->list->size) {
        ui_set_message(state, 1, "没有选中的日程。");
        return 0;
    }

    item = &state->list->items[index];

    if (strcmp(item->status, "已完成") == 0) {
        safe_copy(item->status, "未完成", MAX_LEN);
    } else {
        safe_copy(item->status, "已完成", MAX_LEN);
    }

    get_now_string(item->updated_at, MAX_LEN);
    state->list->dirty = 1;

    if (save_if_dirty(state->data_file, state->list)) {
        ui_set_message(state, 0, "状态已切换并保存。");
    } else {
        ui_set_message(state, 1, "状态已切换，但保存失败。请按 Ctrl+S 重试。");
    }

    return 1;
}

static void search_keyword(UiState *state) {
    char keyword[MAX_LEN];

    if (!input_text_modal("关键词查询", "请输入关键词：", keyword, MAX_LEN, state->keyword, 0, 0, 0)) {
        ui_set_message(state, 0, "已取消关键词查询。");
        return;
    }

    safe_copy(state->keyword, keyword, MAX_LEN);
    state->filter_mode = FILTER_KEYWORD;
    state->selected = 0;
    state->top = 0;
    ui_set_message(state, 0, "已按关键词筛选：%s", state->keyword);
}

static void search_date_range(UiState *state) {
    char start_text[MAX_LEN];
    char end_text[MAX_LEN];
    time_t start_time = 0;
    time_t end_time = 0;

    if (!input_text_modal("日期范围查询", "起始日期，可留空，例如 2026-06-01：", start_text, MAX_LEN, state->range_start, 1, 1, 0)) {
        ui_set_message(state, 0, "已取消日期范围查询。");
        return;
    }

    if (!input_text_modal("日期范围查询", "结束日期，可留空，例如 2026-06-30：", end_text, MAX_LEN, state->range_end, 1, 1, 1)) {
        ui_set_message(state, 0, "已取消日期范围查询。");
        return;
    }

    if (start_text[0] == '\0' && end_text[0] == '\0') {
        ui_set_message(state, 1, "起始日期和结束日期不能同时为空。");
        return;
    }

    if (start_text[0] != '\0') {
        parse_datetime(start_text, &start_time, 0);
    }

    if (end_text[0] != '\0') {
        parse_datetime(end_text, &end_time, 1);
    }

    if (start_text[0] != '\0' && end_text[0] != '\0' && difftime(end_time, start_time) < 0) {
        ui_set_message(state, 1, "结束日期不能早于起始日期。");
        return;
    }

    safe_copy(state->range_start, start_text, MAX_LEN);
    safe_copy(state->range_end, end_text, MAX_LEN);
    state->filter_mode = FILTER_DATE_RANGE;
    state->selected = 0;
    state->top = 0;
    ui_set_message(state, 0, "已按日期范围筛选。");
}

static void clear_filter(UiState *state) {
    state->filter_mode = FILTER_ALL;
    state->keyword[0] = '\0';
    state->range_start[0] = '\0';
    state->range_end[0] = '\0';
    state->selected = 0;
    state->top = 0;
    ui_set_message(state, 0, "已返回全部日程。");
}

static void detail_loop(UiState *state, int id) {
    while (1) {
        int index = list_find_index_by_id(state->list, id);
        int ch = 0;

        if (index < 0) {
            ui_set_message(state, 1, "该日程不存在，可能已经被删除。");
            return;
        }

        draw_detail_screen(&state->list->items[index]);
        ch = getch();

        if (ch == CTRL_KEY('Z') || ch == '\n' || ch == '\r' || ch == 27 || ch == '0') {
            ui_set_message(state, 0, "已返回日程列表。");
            return;
        }

        if (ch == CTRL_KEY('E') || ch == 'e' || ch == 'E') {
            edit_schedule_form(state, index);
        } else if (ch == CTRL_KEY('D') || ch == 'd' || ch == 'D') {
            delete_selected_schedule(state, index);
            return;
        } else if (ch == CTRL_KEY('T') || ch == 't' || ch == 'T') {
            toggle_selected_status(state, index);
        }
    }
}

static int confirm_exit(UiState *state) {
    if (!state->list->dirty) {
        return confirm_modal("退出系统", "确认退出日程管理系统？", "Y/Enter退出 N/C/Ctrl+Z取消");
    }

    while (1) {
        int top = 0;
        int left = 0;
        int height = 0;
        int width = 0;
        int ch = 0;

        draw_modal_box("退出系统", &top, &left, &height, &width);
        draw_text_limited(top + 3, left + 3, "当前有未保存修改。", width - 6);

        attron(COLOR_PAIR(PAIR_HINT));
        draw_text_limited(top + height - 2, left + 3, "Y保存并退出 N不保存退出 C/Ctrl+Z取消", width - 6);
        attroff(COLOR_PAIR(PAIR_HINT));

        refresh();

        ch = getch();

        if (ch == CTRL_KEY('Z') || ch == 27 || ch == 'c' || ch == 'C') {
            return 0;
        }

        if (ch == 'y' || ch == 'Y' || ch == '\n' || ch == '\r') {
            if (!save_if_dirty(state->data_file, state->list)) {
                ui_set_message(state, 1, "保存失败，已取消退出。");
                return 0;
            }

            return 1;
        }

        if (ch == 'n' || ch == 'N') {
            return 1;
        }
    }
}

void run_app(const char *data_file) {
    ScheduleList list;
    UiState state;
    int running = 1;

    memset(&state, 0, sizeof(state));
    list_init(&list);

    if (!load_schedules(data_file, &list)) {
        fprintf(stderr, "错误：加载数据失败。\n");
        list_free(&list);
        return;
    }

    ncurses_init();

    state.data_file = data_file;
    state.list = &list;
    state.selected = 0;
    state.top = 0;
    state.filter_mode = FILTER_ALL;
    ui_set_message(&state, 0, "已加载数据。按 Ctrl+N 新建日程，按 Ctrl+X 退出。");

    while (running) {
        int ch = 0;
        int index = -1;
        int visible_rows = 0;
        int rows = 0;
        int cols = 0;

        rebuild_results(&state);
        draw_main_screen(&state);

        ch = getch();
        ui_clear_message(&state);

        getmaxyx(stdscr, rows, cols);
        (void)cols;

        visible_rows = rows - 8;

        if (visible_rows < 1) {
            visible_rows = 1;
        }

        switch (ch) {
            case KEY_UP:
                if (state.selected > 0) {
                    state.selected--;
                }
                break;

            case KEY_DOWN:
                if (state.selected >= 0 && (size_t)(state.selected + 1) < state.result_count) {
                    state.selected++;
                }
                break;

            case KEY_PPAGE:
                state.selected -= visible_rows;
                if (state.selected < 0) {
                    state.selected = 0;
                }
                break;

            case KEY_NPAGE:
                if (state.result_count > 0) {
                    state.selected += visible_rows;
                    if ((size_t)state.selected >= state.result_count) {
                        state.selected = (int)state.result_count - 1;
                    }
                }
                break;

            case KEY_HOME:
                state.selected = state.result_count > 0 ? 0 : -1;
                state.top = 0;
                break;

            case KEY_END:
                if (state.result_count > 0) {
                    state.selected = (int)state.result_count - 1;
                }
                break;

            case CTRL_KEY('N'):
            case 'n':
            case 'N':
                add_schedule_form(&state);
                break;

            case CTRL_KEY('F'):
            case 'f':
            case 'F':
                search_keyword(&state);
                break;

            case CTRL_KEY('R'):
                search_date_range(&state);
                break;

            case CTRL_KEY('U'):
            case 'u':
            case 'U':
                state.filter_mode = FILTER_UPCOMING;
                state.selected = 0;
                state.top = 0;
                ui_set_message(&state, 0, "已切换到未来未完成日程。");
                break;

            case CTRL_KEY('A'):
            case 'a':
            case 'A':
                clear_filter(&state);
                break;

            case CTRL_KEY('E'):
            case 'e':
            case 'E':
                index = current_list_index(&state);
                edit_schedule_form(&state, index);
                break;

            case CTRL_KEY('D'):
            case 'd':
            case 'D':
                index = current_list_index(&state);
                delete_selected_schedule(&state, index);
                break;

            case CTRL_KEY('T'):
            case 't':
            case 'T':
                index = current_list_index(&state);
                toggle_selected_status(&state, index);
                break;

            case CTRL_KEY('S'):
            case 's':
            case 'S':
                if (save_if_dirty(state.data_file, state.list)) {
                    ui_set_message(&state, 0, "保存成功。");
                } else {
                    ui_set_message(&state, 1, "保存失败。");
                }
                break;

            case CTRL_KEY('Z'):
                if (state.filter_mode != FILTER_ALL) {
                    clear_filter(&state);
                } else {
                    ui_set_message(&state, 0, "当前已经是主界面。按 Ctrl+X 可退出系统。");
                }
                break;

            case CTRL_KEY('X'):
            case '0':
                if (confirm_exit(&state)) {
                    running = 0;
                } else {
                    ui_set_message(&state, 0, "已取消退出。");
                }
                break;

            case '\n':
            case '\r':
                index = current_list_index(&state);
                if (index >= 0) {
                    detail_loop(&state, state.list->items[index].id);
                } else {
                    ui_set_message(&state, 1, "没有可查看的日程。");
                }
                break;

            case KEY_RESIZE:
                break;

            default:
                ui_set_message(&state, 1, "无效按键。可按 Ctrl+N 新建，Ctrl+F 搜索，Ctrl+X 退出。");
                break;
        }
    }

    endwin();
    list_free(&list);
}
