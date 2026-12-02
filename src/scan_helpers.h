#ifndef SCAN_HELPERS_H
#define SCAN_HELPERS_H

#include <stddef.h>
#include <stdint.h>

typedef enum { SCAN_PATH_DEFAULT, SCAN_PATH_WARN, SCAN_PATH_BAD } ScanPathSeverity;

typedef struct {
    const char* path;  // Borrowed from the command's directory index.
    ScanPathSeverity severity;
} ScanPath;

typedef struct {
    ScanPath* items;
    size_t count;
} ScanPaths;

void remember_path(ScanPaths* paths, const char* path);
void remember_path_severity(ScanPaths* paths, const char* path, ScanPathSeverity severity);
void print_scan_paths(const ScanPaths* paths, const char* heading);
int is_sector_empty(const uint8_t* sector_data);

#endif
