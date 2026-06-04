#include "schedule.h"

int main(int argc, char *argv[]) {
    const char *data_file = DEFAULT_DATA_FILE;

    if (argc >= 2) {
        data_file = argv[1];
    }

    run_app(data_file);
    return 0;
}
