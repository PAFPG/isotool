#ifndef ISO_DIRECTORY_H
#define ISO_DIRECTORY_H

#include "image_format.h"

typedef struct {
    char* path;
    uint32_t start_lba, end_lba, size;
    uint8_t is_directory;
} DirectoryEntry;

typedef struct {
    DirectoryEntry* entries;
    size_t count, capacity;
} DirectoryIndex;

int load_directory(DirectoryIndex* index, const ImageFormat* format, const char* path);
int load_directory_from_file(DirectoryIndex* index, const ImageFormat* format, FILE* file);
void free_directory_entries(DirectoryIndex* index);
DirectoryEntry* find_file_by_sector(const DirectoryIndex* index, uint32_t sector);
DirectoryEntry* find_file_by_path(const DirectoryIndex* index, const char* path);
void normalize_non_ascii(char* path);

#endif
