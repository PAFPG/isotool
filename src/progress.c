#include "progress.h"
#include "platform.h"

#include <string.h>

#define EMPTY_BAR "...................."
#define FULL_BAR  "oooooooooooooooooooo"

static void show_progress(Progress* progress, int percent, int finished) {
    int width = (int)sizeof EMPTY_BAR - 1;
    int filled = percent * width / 100;
    if (progress->visible) putchar('\r');
    printf("%s: [%.*s%.*s] %3d%%%s", progress->label, filled, FULL_BAR,
           width - filled, EMPTY_BAR, percent, finished ? "\n" : "");
    fflush(stdout);
    progress->visible = !finished;
    progress->percent = percent;
}

Progress progress_start(const char* label, uint64_t total) {
    Progress progress = {label, total, total && platform_stdout_is_terminal(), 0, -1};
    progress_update(&progress, 0);
    return progress;
}

void progress_update(Progress* progress, uint64_t done) {
    if (!progress->terminal) return;
    int percent = done >= progress->total ? 99 :
                  (int)((double)done * 100.0 / (double)progress->total);
    if (percent > 99) percent = 99;
    if (!progress->visible || progress->percent != percent) show_progress(progress, percent, 0);
}

void progress_clear(Progress* progress) {
    if (!progress->visible) return;
    printf("\r%*s\r", (int)strlen(progress->label) + (int)sizeof(": [" EMPTY_BAR "] 100%") - 1, "");
    fflush(stdout);
    progress->visible = 0;
}

void progress_finish(Progress* progress) {
    show_progress(progress, 100, 1);
}
