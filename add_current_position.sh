#!/usr/bin/env bash
set -euo pipefail

if [ ! -f "Makefile" ] || [ ! -f "src/ui.c" ]; then
    echo "错误：请在 schedule_manager_project 项目根目录运行。"
    exit 1
fi

cp src/ui.c "src/ui.c.bak.position.$(date +%Y%m%d_%H%M%S)"

python3 - <<'PY'
from pathlib import Path
import re

path = Path("src/ui.c")
text = path.read_text(encoding="utf-8")

helper = r'''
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

    snprintf(right_text, sizeof(right_text), "当前位置：%s", position);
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

'''

if "static void draw_top_bar_text(" not in text:
    marker = '''static void draw_status_text(int y, int x, const char *status, int width) {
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

'''

    if marker not in text:
        raise SystemExit("错误：未找到 draw_status_text 函数，无法安全插入顶部状态函数。")

    text = text.replace(marker, marker + helper)

# 主列表界面：右上角显示全部日程 / 关键词查询 / 日期范围查询 / 未来未完成
text, count_main = re.subn(
    r'''    attron\(COLOR_PAIR\(PAIR_TITLE\) \| A_BOLD\);
    mvprintw\(0, 2, "日程管理系统"\);
    attroff\(COLOR_PAIR\(PAIR_TITLE\) \| A_BOLD\);''',
    '''    draw_top_bar_text(main_position_text(state));''',
    text,
    count=1
)

if count_main != 1:
    raise SystemExit("错误：未能替换主界面顶部标题。")

# 详情界面：右上角显示日程详情
text, count_detail = re.subn(
    r'''    attron\(COLOR_PAIR\(PAIR_TITLE\) \| A_BOLD\);
    mvprintw\(0, 2, "日程详情"\);
    attroff\(COLOR_PAIR\(PAIR_TITLE\) \| A_BOLD\);''',
    '''    draw_top_bar_text("日程详情");''',
    text,
    count=1
)

if count_detail != 1:
    raise SystemExit("错误：未能替换详情界面顶部标题。")

# 弹窗界面：新建日程 / 修改日程 / 删除日程 / 退出系统 / 查询弹窗等，右上角显示弹窗标题
if "draw_top_bar_text(title);" not in text:
    old = '''    erase();

    for (int y = *top + 1; y < *top + *height - 1; y++) {'''

    new = '''    erase();
    draw_top_bar_text(title);

    for (int y = *top + 1; y < *top + *height - 1; y++) {'''

    if old not in text:
        raise SystemExit("错误：未能找到 draw_modal_box 中的 erase 位置。")

    text = text.replace(old, new, 1)

path.write_text(text, encoding="utf-8")
PY

find . -path ./build -prune -o -type f -exec touch {} +

make clean
make
