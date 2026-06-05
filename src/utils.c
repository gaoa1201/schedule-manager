#define _POSIX_C_SOURCE 200809L

#include "schedule.h"

#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t g_cancel_requested = 0;
static struct sigaction g_old_tstp_action;
static int g_has_old_tstp_action = 0;

static void ctrl_z_handler(int signo) {
    (void)signo;
    g_cancel_requested = 1;
    ssize_t unused = write(STDOUT_FILENO, "\n", 1);
    (void)unused;
}

void setup_ctrl_z_cancel(void) {
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = ctrl_z_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;

    if (sigaction(SIGTSTP, &action, &g_old_tstp_action) == 0) {
        g_has_old_tstp_action = 1;
        atexit(restore_ctrl_z_cancel);
    }
}

void restore_ctrl_z_cancel(void) {
    if (g_has_old_tstp_action) {
        sigaction(SIGTSTP, &g_old_tstp_action, NULL);
        g_has_old_tstp_action = 0;
    }
}

int input_cancel_requested(void) {
    return g_cancel_requested ? 1 : 0;
}

void input_clear_cancel_requested(void) {
    g_cancel_requested = 0;
}

void clear_screen(void) {
    printf("\033[2J\033[H");
}

void wait_enter(void) {
    printf("\n按回车键继续...");
    fflush(stdout);

    input_clear_cancel_requested();
    errno = 0;

    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF) {
        if (input_cancel_requested()) {
            clearerr(stdin);
            return;
        }
    }

    if (input_cancel_requested() || errno == EINTR) {
        clearerr(stdin);
    }
}

void safe_copy(char *dest, const char *src, size_t size) {
    if (size == 0) {
        return;
    }

    if (src == NULL) {
        dest[0] = '\0';
        return;
    }

    strncpy(dest, src, size - 1);
    dest[size - 1] = '\0';
}

static void remove_newline(char *str) {
    size_t len = strlen(str);

    while (len > 0 && (str[len - 1] == '\n' || str[len - 1] == '\r')) {
        str[len - 1] = '\0';
        len--;
    }
}

void trim_spaces(char *str) {
    remove_newline(str);

    size_t start = 0;
    while (str[start] != '\0' && isspace((unsigned char)str[start])) {
        start++;
    }

    if (start > 0) {
        memmove(str, str + start, strlen(str + start) + 1);
    }

    size_t len = strlen(str);
    while (len > 0 && isspace((unsigned char)str[len - 1])) {
        str[len - 1] = '\0';
        len--;
    }
}

void input_line(const char *prompt, char *buffer, size_t size) {
    if (buffer == NULL || size == 0) {
        return;
    }

    printf("%s", prompt);
    fflush(stdout);

    input_clear_cancel_requested();
    errno = 0;

    if (fgets(buffer, (int)size, stdin) == NULL) {
        buffer[0] = '\0';

        if (input_cancel_requested() || errno == EINTR) {
            clearerr(stdin);
        }

        return;
    }

    trim_spaces(buffer);
}

void input_required(const char *prompt, char *buffer, size_t size) {
    while (1) {
        input_line(prompt, buffer, size);

        if (input_cancel_requested()) {
            buffer[0] = '\0';
            return;
        }

        if (strlen(buffer) > 0) {
            return;
        }

        printf("输入不能为空，请重新输入。\n");
    }
}

void sanitize_field(char *str) {
    for (size_t i = 0; str[i] != '\0'; i++) {
        if (str[i] == '|' || str[i] == '\n' || str[i] == '\r') {
            str[i] = '/';
        }
    }
}

void get_now_string(char *buffer, size_t size) {
    time_t now = time(NULL);
    struct tm *tm_now = localtime(&now);

    if (tm_now == NULL) {
        safe_copy(buffer, "1970-01-01 00:00:00", size);
        return;
    }

    strftime(buffer, size, "%Y-%m-%d %H:%M:%S", tm_now);
}

int parse_datetime(const char *text, time_t *out_time, int end_of_day) {
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    char extra = '\0';

    if (sscanf(text, "%d-%d-%d %d:%d %c", &year, &month, &day, &hour, &minute, &extra) == 5) {
        /* YYYY-MM-DD HH:MM */
    } else if (sscanf(text, "%d-%d-%d %c", &year, &month, &day, &extra) == 3) {
        if (end_of_day) {
            hour = 23;
            minute = 59;
        } else {
            hour = 0;
            minute = 0;
        }
    } else {
        return 0;
    }

    if (year < 1900 || month < 1 || month > 12 || day < 1 || day > 31 ||
        hour < 0 || hour > 23 || minute < 0 || minute > 59) {
        return 0;
    }

    struct tm value;
    memset(&value, 0, sizeof(value));

    value.tm_year = year - 1900;
    value.tm_mon = month - 1;
    value.tm_mday = day;
    value.tm_hour = hour;
    value.tm_min = minute;
    value.tm_sec = end_of_day ? 59 : 0;
    value.tm_isdst = -1;

    time_t result = mktime(&value);
    if (result == (time_t)-1) {
        return 0;
    }

    struct tm *checked = localtime(&result);
    if (checked == NULL) {
        return 0;
    }

    if (checked->tm_year != year - 1900 ||
        checked->tm_mon != month - 1 ||
        checked->tm_mday != day ||
        checked->tm_hour != hour ||
        checked->tm_min != minute) {
        return 0;
    }

    if (out_time != NULL) {
        *out_time = result;
    }

    return 1;
}

int format_datetime(time_t value, char *buffer, size_t size) {
    struct tm *tm_value = localtime(&value);

    if (tm_value == NULL) {
        if (size > 0) {
            buffer[0] = '\0';
        }
        return 0;
    }

    if (strftime(buffer, size, "%Y-%m-%d %H:%M", tm_value) == 0) {
        if (size > 0) {
            buffer[0] = '\0';
        }
        return 0;
    }

    return 1;
}

void input_datetime(const char *prompt, char *buffer, size_t size) {
    while (1) {
        input_required(prompt, buffer, size);

        if (input_cancel_requested()) {
            buffer[0] = '\0';
            return;
        }

        if (parse_datetime(buffer, NULL, 0)) {
            return;
        }

        printf("时间格式错误，请输入 YYYY-MM-DD 或 YYYY-MM-DD HH:MM。\n");
    }
}
