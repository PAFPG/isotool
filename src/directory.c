#include "platform.h"
#include "directory.h"
#include "image_io.h"

#include <stdlib.h>
#include <string.h>

static void add_directory_entry(DirectoryIndex* index, const char* path, uint32_t start_lba, uint32_t end_lba,
                         uint32_t size, uint8_t is_directory) {
    // Expand array if needed
    if (index->count == index->capacity) {
        size_t          new_capacity = index->capacity == 0 ? 16 : index->capacity * 2;
        DirectoryEntry* new_entries =
            realloc(index->entries, new_capacity * sizeof(DirectoryEntry));
        if (!new_entries) {
            fprintf(stderr, "Error: Memory allocation failed.\n");
            return;
        }

        index->entries = new_entries;
        index->capacity = new_capacity;
    }

    // Add new entry
    char* entry_path = strdup(path);
    if (!entry_path) {
        fprintf(stderr, "Error: Memory allocation failed.\n");
        return;
    }

    index->entries[index->count].path = entry_path;
    index->entries[index->count].start_lba = start_lba;
    index->entries[index->count].end_lba = end_lba;
    index->entries[index->count].size = size;
    index->entries[index->count].is_directory = is_directory;
    index->count++;
}

typedef struct DirectoryParent {
    uint32_t lba;
    const struct DirectoryParent* parent;
} DirectoryParent;

static uint32_t read_le32(const uint8_t* bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static int list_directory(DirectoryIndex* index, const ImageFormat* format, FILE* iso_file,
                          uint32_t lba, const char* path_prefix, uint32_t dir_size,
                          const DirectoryParent* parent, uint64_t image_sectors) {
    uint8_t buffer[SECTOR_SIZE];
    DirectoryParent current = {lba, parent};
    unsigned depth = 0;
    for (; parent; parent = parent->parent)
        if (parent->lba == lba || ++depth >= 64) return 0;
    if (!dir_size || lba + ((uint64_t)dir_size + SECTOR_SIZE - 1) / SECTOR_SIZE > image_sectors)
        return 0;

    while (dir_size) {
        if (!format->read_sector(iso_file, lba++, buffer)) return 0;
        uint32_t limit = dir_size < SECTOR_SIZE ? dir_size : SECTOR_SIZE;
        uint32_t offset = 0;
        while (offset < limit) {
            uint8_t length = buffer[offset];
            if (length == 0)
                break;  // End of directory entries in this sector

            if (length < 34 || length > limit - offset) return 0;

            uint8_t name_length = buffer[offset + 32];
            if (!name_length || name_length > length - 33) return 0;
            uint8_t name_byte = buffer[offset + 33];  // First byte of the name
            char    file_name[256] = {0};
            memcpy(file_name, buffer + offset + 33, name_length);
            file_name[name_length] = '\0';

            // Skip "." and ".." entries
            if (name_byte == 0x00 || name_byte == 0x01) {
                offset += length;
                continue;
            }

            uint32_t extent_lba = read_le32(buffer + offset + 2);
            uint32_t extent_size = read_le32(buffer + offset + 10);
            uint8_t  file_flags = buffer[offset + 25];

            // ISO9660 adds ;1 to filenames, strip it
            char* semicolon = strchr(file_name, ';');
            if (semicolon)
                *semicolon = '\0';

            // Construct full path
            char full_path[4096];
            snprintf(full_path, sizeof(full_path), "%s%s%s", path_prefix,
                     (strcmp(path_prefix, "/") == 0 ? "" : "/"), file_name);

            // Add entry to the dynamic array
            uint64_t blocks = ((uint64_t)extent_size + SECTOR_SIZE - 1) / SECTOR_SIZE;
            uint64_t end_lba = blocks ? extent_lba + blocks - 1 : extent_lba;
            if (end_lba > UINT32_MAX) return 0;
            add_directory_entry(index, full_path, extent_lba, (uint32_t)end_lba, extent_size,
                                file_flags & 0x02);

            if ((file_flags & 0x02) &&
                !list_directory(index, format, iso_file, extent_lba, full_path, extent_size,
                                &current, image_sectors)) return 0;

            offset += length;
        }

        dir_size -= limit;
    }
    return 1;
}

DirectoryEntry* find_file_by_sector(const DirectoryIndex* index, uint32_t sector) {
    for (size_t i = 0; i < index->count; i++) {
        if (index->entries[i].size && sector >= index->entries[i].start_lba &&
            sector <= index->entries[i].end_lba) {
            return &index->entries[i];
        }
    }
    return NULL;  // Not found
}

// Function to normalize non-ASCII characters (replace with _)
void normalize_non_ascii(char* path) {
    for (unsigned char* p = (unsigned char*)path; *p; p++) {
        unsigned char c = *p;
        // Keep only safe ASCII characters: a-z, A-Z, 0-9, /, _, -, .
        // Replace everything else (including all diacritics) with _
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '/' || c == '_' || c == '-' ||
              c == '.')) {
            *p = '_';
        }
    }
}

// Function to find a directory entry by path (case-insensitive)
DirectoryEntry* find_file_by_path(const DirectoryIndex* index, const char* path) {
    // Create normalized versions for comparison
    char normalized_search[4096];
    strncpy(normalized_search, path, sizeof(normalized_search) - 1);
    normalized_search[sizeof(normalized_search) - 1] = '\0';
    normalize_non_ascii(normalized_search);

    // Debug: uncomment to see normalized search path
    printf("  DEBUG: Searching for normalized: '%s'\n", normalized_search);

    for (size_t i = 0; i < index->count; i++) {
        if (!index->entries[i].is_directory) {
            char normalized_entry[4096];
            strncpy(normalized_entry, index->entries[i].path,
                    sizeof(normalized_entry) - 1);
            normalized_entry[sizeof(normalized_entry) - 1] = '\0';
            normalize_non_ascii(normalized_entry);

            // Debug: uncomment to see all comparisons
            printf("    DEBUG: Comparing with: '%s' (original: '%s')\n",
                   normalized_entry, index->entries[i].path);

            if (platform_casecmp(normalized_entry, normalized_search) == 0) {
                return &index->entries[i];
            }
        }
    }
    return NULL;
}

int load_directory(DirectoryIndex* index, const ImageFormat* format, const char* path) {
    FILE* file = fopen(path, "rb");
    if (!file) {
        perror("Error opening file");
        return 0;
    }
    int loaded = load_directory_from_file(index, format, file);
    fclose(file);
    if (!loaded) fprintf(stderr, "Cannot read ISO 9660 directory: %s\n", path);
    return loaded;
}

int load_directory_from_file(DirectoryIndex* index, const ImageFormat* format, FILE* file) {
    uint8_t pvd[SECTOR_SIZE];
    int64_t size = platform_file_size(file);
    if (size < 0 || !format->read_sector(file, PVD_START_SECTOR, pvd) ||
        memcmp(pvd, "\x01" "CD001\x01", 7) || pvd[156] < 34)
        return 0;
    if (list_directory(index, format, file, read_le32(pvd + 158), "/",
                       read_le32(pvd + 166), NULL, (uint64_t)size / format->sector_size))
        return 1;
    free_directory_entries(index);
    return 0;
}

void free_directory_entries(DirectoryIndex* index) {
    for (size_t i = 0; i < index->count; ++i) free(index->entries[i].path);
    free(index->entries);
    *index = (DirectoryIndex){0};
}
