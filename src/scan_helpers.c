#include "scan_helpers.h"
#include "platform.h"

#include <stdlib.h>
#include <string.h>

#include "image_io.h"

void remember_path(ScanPaths* paths, const char* path) {
    remember_path_severity(paths, path, SCAN_PATH_DEFAULT);
}

void remember_path_severity(ScanPaths* paths, const char* path, ScanPathSeverity severity) {
    for (size_t i = 0; i < paths->count; ++i) {
        ScanPath* item = &paths->items[i];
        if (strcmp(item->path, path) == 0) {
            if (severity > item->severity) item->severity = severity;
            return;
        }
    }
    ScanPath* items = realloc(paths->items, (paths->count + 1) * sizeof(*items));
    if (!items) {
        perror("Error reallocating memory for distinct files");
        return;
    }
    paths->items = items;
    paths->items[paths->count++] = (ScanPath){path, severity};
}

void print_scan_paths(const ScanPaths* paths, const char* heading) {
    if (!paths->count) return;
    int color = platform_stdout_color();
    printf("\n%s%s%s\n", platform_color(color, ISO_TOOL_ANSI_BRIGHT_BLUE), heading,
           platform_color(color, ISO_TOOL_ANSI_RESET));
    for (size_t i = 0; i < paths->count; ++i) {
        const ScanPath* item = &paths->items[i];
        const char* style = item->severity == SCAN_PATH_BAD ? ISO_TOOL_ANSI_RED :
                            item->severity == SCAN_PATH_WARN ? ISO_TOOL_ANSI_YELLOW : ISO_TOOL_ANSI_CYAN;
        printf("  %s%s%s\n", platform_color(color, style), item->path,
               platform_color(color, ISO_TOOL_ANSI_RESET));
    }
}

int is_sector_empty(const uint8_t* sector_data) {
    for (int i = 0; i < SECTOR_SIZE; i++) {
        if (sector_data[i] != 0) {
            return 0;  // Not empty
        }
    }
    return 1;  // Empty (all zeros)
}
