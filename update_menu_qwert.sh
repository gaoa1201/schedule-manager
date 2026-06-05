#!/usr/bin/env bash
set -e

cp src/ui.c src/ui.c.bak

python3 - <<'PY'
from pathlib import Path

path = Path("src/ui.c")
text = path.read_text(encoding="utf-8")

def find_func(text, name):
    start = text.find(name)
    if start == -1:
        return None

    brace = text.find("{", start)
    depth = 0

    for i in range(brace, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return start, i + 1

    return None

# 删除 query_menu 函数
pos = find_func(text, "static void query_menu")
if pos:
    text = text[:pos[0]] + text[pos[1]:]

# 替换 run_app 函数
pos = find_func(text, "void run_app")
if not pos:
    raise SystemExit("没有找到 run_app 函数")

new_run_app = r'''void run_app(const char *data_file) {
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

        printf("n. 新建日程\n");
        printf("q. 查看全部日程\n");
        printf("w. 按关键词查询\n");
        printf("e. 按日期范围查询\n");
        printf("r. 查看未来未完成日程\n");
        printf("t. 按 ID 直接查看详情/管理\n");
        printf("f. 查看原始数据文件\n");
        printf("0. 退出系统\n");

        char choice[MAX_LEN];
        input_line("\n请选择操作：", choice, MAX_LEN);

        if (strcmp(choice, "n") == 0 || strcmp(choice, "N") == 0) {
            add_schedule_ui(data_file, &list);
        } else if (strcmp(choice, "q") == 0 || strcmp(choice, "Q") == 0) {
            query_all(data_file, &list);
        } else if (strcmp(choice, "w") == 0 || strcmp(choice, "W") == 0) {
            query_keyword(data_file, &list);
        } else if (strcmp(choice, "e") == 0 || strcmp(choice, "E") == 0) {
            query_date_range(data_file, &list);
        } else if (strcmp(choice, "r") == 0 || strcmp(choice, "R") == 0) {
            query_upcoming(data_file, &list);
        } else if (strcmp(choice, "t") == 0 || strcmp(choice, "T") == 0) {
            clear_screen();
            print_title("按 ID 查看详情/管理");
            show_brief_list(&list);
            open_detail_by_id_prompt(data_file, &list);
        } else if (strcmp(choice, "f") == 0 || strcmp(choice, "F") == 0) {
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
'''

text = text[:pos[0]] + new_run_app + text[pos[1]:]
path.write_text(text, encoding="utf-8")
PY

echo "修改完成，原文件已备份为 src/ui.c.bak"