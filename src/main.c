#define _POSIX_C_SOURCE 200809L

#include "schedule.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

static int build_default_data_path(char *buffer, size_t size) {
    char exe_path[PATH_MAX];
    ssize_t len;
    char *last_slash = NULL;

    len = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);

    if (len <= 0) {
        return 0;
    }

    exe_path[len] = '\0';

    last_slash = strrchr(exe_path, '/');
    if (last_slash == NULL) {
        return 0;
    }

    *last_slash = '\0';

    if (snprintf(buffer, size, "%s/%s", exe_path, DEFAULT_DATA_FILE) >= (int)size) {
        return 0;
    }

    return 1;
}

int main(int argc, char *argv[]) {
    char default_data_file[PATH_MAX];
    const char *data_file = DEFAULT_DATA_FILE;

    if (argc >= 2) {
        data_file = argv[1];
    } else if (build_default_data_path(default_data_file, sizeof(default_data_file))) {
        data_file = default_data_file;
    }

    run_app(data_file);
    return 0;
}
