#ifndef ISOTOOL_PROGRESS_H
#define ISOTOOL_PROGRESS_H

#include <stdint.h>

typedef struct {
    const char* label;
    uint64_t total;
    int terminal, visible, percent;
} Progress;

Progress progress_start(const char* label, uint64_t total);
void progress_update(Progress* progress, uint64_t done);
void progress_clear(Progress* progress);
void progress_finish(Progress* progress);

#endif
