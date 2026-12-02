#include "file_ops.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "image_io.h"
#include "platform.h"
#include "progress.h"

// A directory import reports errors against the normalized path it searched for.
static uint8_t* read_replacement(FILE* disk, const DirectoryEntry* entry,
                                 const char* data_path, const char* normalized_path) {
    int64_t file_size = platform_file_size(disk);
    if (file_size < 0) {
        perror("Failed to determine replacement file size");
        return NULL;
    }
    if (file_size != entry->size) {
        if (normalized_path) {
            fprintf(stderr, "Warning: File size mismatch for '%s' (disk: %" PRId64 " bytes, ISO: "
                            "%u bytes) - skipping\n", normalized_path, file_size, entry->size);
        } else {
            fprintf(stderr, "Error: Replacement file size (%" PRId64 " bytes) does not match the ISO "
                            "file size (%u bytes) for '%s'\n", file_size, entry->size, entry->path);
        }
        return NULL;
    }

    size_t size = entry->size;
    uint8_t* data = malloc(size);
    if (!data) {
        if (normalized_path)
            fprintf(stderr, "Error: Cannot allocate memory for '%s'\n", normalized_path);
        else
            perror("Failed to allocate memory for replacement data");
        return NULL;
    }

    if (fread(data, 1, size, disk) != size) {
        if (normalized_path)
            fprintf(stderr, "Error: Cannot read file '%s'\n", data_path);
        else
            fprintf(stderr, "Error: Could not read replacement data for '%s'\n", entry->path);
        free(data);
        return NULL;
    }
    return data;
}

static size_t read_file_sector(const ImageFormat* format, FILE* image, const DirectoryEntry* entry,
                               uint32_t lba, uint8_t* sector) {
    read_sector(format, image, lba, sector);
    size_t tail = entry->size % SECTOR_SIZE;
    return lba == entry->end_lba && tail != 0 ? tail : SECTOR_SIZE;
}

static void replace_file_data(const ImageFormat* format, FILE* image,
                              const DirectoryEntry* entry, const uint8_t* data) {
    uint32_t lba = entry->start_lba;
    uint32_t remaining = entry->size;
    while (remaining) {
        uint8_t sector[SECTOR_SIZE];
        size_t count = remaining < SECTOR_SIZE ? remaining : SECTOR_SIZE;
        read_sector(format, image, lba, sector);
        memcpy(sector, data, count);
        write_sector(format, image, lba++, sector);
        data += count;
        remaining -= (uint32_t)count;
    }
    if (fflush(image) != 0) {
        perror("Failed to finish writing file data");
        exit(1);
    }
}

void import_file_by_sector(const ImageFormat* format, const DirectoryIndex* directory,
                           const char* image_path, const char* data_path, uint32_t lba) {
    FILE* image = fopen(image_path, "r+b");
    if (!image) {
        perror("Failed to open ISO file");
        return;
    }
    FILE* disk = fopen(data_path, "rb");
    if (!disk) {
        perror("Failed to open data file");
        fclose(image);
        return;
    }
    const DirectoryEntry* entry = find_file_by_sector(directory, lba);
    if (!entry) {
        fprintf(stderr, "Error: No file found at LBA %u\n", lba);
    } else {
        uint8_t* data = read_replacement(disk, entry, data_path, NULL);
        if (data) {
            replace_file_data(format, image, entry, data);
            int color = platform_stdout_color();
            const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);
            printf("%sSuccessfully replaced%s sectors %u-%u in the ISO file for file '%s%s%s'\n",
                   platform_color(color, ISO_TOOL_ANSI_GREEN), reset, entry->start_lba, entry->end_lba,
                   platform_color(color, ISO_TOOL_ANSI_CYAN), entry->path, reset);
            free(data);
        }
    }
    fclose(image);
    fclose(disk);
}

static int all_zero(const uint8_t* data, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        if (data[i] != 0) return 0;
    }
    return 1;
}

static void print_import_result(const char* label, const char* style, const char* path, const char* suffix) {
    int color = platform_stdout_color();
    const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);
    printf("%s%s%s: %s%s%s%s", platform_color(color, style), label, reset,
           platform_color(color, ISO_TOOL_ANSI_CYAN), path, reset, suffix);
}

void import_matching_file(const ImageFormat* format, const DirectoryEntry* entry,
                          const char* image_path, const char* data_path, const char* iso_path) {
    FILE* disk = fopen(data_path, "rb");
    if (!disk) {
        fprintf(stderr, "Warning: Cannot open file %s\n", data_path);
        return;
    }
    uint8_t* data = read_replacement(disk, entry, data_path, iso_path);
    fclose(disk);
    if (!data) return;

    FILE* image = fopen(image_path, "r+b");
    if (!image) {
        fprintf(stderr, "Error: Cannot open ISO file\n");
        free(data);
        return;
    }
    uint8_t* original = malloc(entry->size);
    if (!original) {
        fprintf(stderr, "Error: Cannot allocate memory for ISO data\n");
        free(data);
        fclose(image);
        return;
    }

    uint32_t copied = 0;
    uint32_t sectors = entry->end_lba - entry->start_lba + 1;
    for (uint32_t i = 0; i < sectors; ++i) {
        uint8_t sector[SECTOR_SIZE];
        size_t count = read_file_sector(format, image, entry, entry->start_lba + i, sector);
        memcpy(original + copied, sector, count);
        copied += (uint32_t)count;
    }

    if (copied != entry->size) {
        fprintf(stderr, "Error: Cannot read ISO data for '%s' (read %u of %u bytes)\n",
                iso_path, copied, entry->size);
    } else if (memcmp(data, original, entry->size) == 0) {
        print_import_result("Skipped", ISO_TOOL_ANSI_YELLOW, iso_path, " (identical)\n");
    } else if (all_zero(data, entry->size)) {
        print_import_result("Skipped", ISO_TOOL_ANSI_YELLOW, iso_path, " (empty file - all 0x00)\n");
    } else {
        replace_file_data(format, image, entry, data);
        printf("Replaced: %s (sectors %u-%u, %u bytes)\n",
               iso_path, entry->start_lba, entry->end_lba, entry->size);
    }
    fclose(image);
    free(data);
    free(original);
}

void export_file_by_sector(const ImageFormat* format, const DirectoryIndex* directory,
                           const char* image_path, uint32_t lba, const char* output_path) {
    FILE* image = fopen(image_path, "rb");
    if (!image) {
        perror("Failed to open ISO file");
        return;
    }
    const DirectoryEntry* entry = find_file_by_sector(directory, lba);
    if (!entry) {
        fprintf(stderr, "Error: No file found at LBA %u\n", lba);
        fclose(image);
        return;
    }
    uint8_t* sector = malloc(SECTOR_SIZE);
    if (!sector) {
        perror("Failed to allocate memory for sector data");
        fclose(image);
        return;
    }
    FILE* output = fopen(output_path, "wb");
    if (!output) {
        perror("Failed to open output file");
    } else {
        uint32_t sectors = entry->end_lba - entry->start_lba + 1;
        for (uint32_t i = 0; i < sectors; ++i) {
            size_t count = read_file_sector(format, image, entry, entry->start_lba + i, sector);
            fwrite(sector, 1, count, output);
        }
        int color = platform_stdout_color();
        const char* cyan = platform_color(color, ISO_TOOL_ANSI_CYAN);
        const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);
        printf("%sSuccessfully exported%s file '%s%s%s' to '%s%s%s'\n",
               platform_color(color, ISO_TOOL_ANSI_GREEN), reset,
               cyan, entry->path, reset, cyan, output_path, reset);
        fclose(output);
    }
    free(sector);
    fclose(image);
}

int copy_sectors(const ImageFormat* source_format, const char* source_path,
                 const char* target_path, uint32_t start_lba, uint32_t end_lba) {
    const ImageFormat* target_format = detect_file_format(target_path);
    FILE* source = fopen(source_path, "rb");
    if (!source) {
        perror("Failed to open source image");
        return 0;
    }
    FILE* target = fopen(target_path, "r+b");
    if (!target) {
        perror("Failed to open target image");
        fclose(source);
        return 0;
    }

    uint8_t buffer[SECTOR_SIZE];
    uint64_t count = (uint64_t)end_lba - start_lba + 1;
    Progress progress = progress_start("Copying sectors", count);
    int ok = 1;
    for (uint32_t lba = start_lba;; ++lba) {
        if (!source_format->read_sector(source, lba, buffer)) {
            progress_clear(&progress);
            fprintf(stderr, "Failed to read %s sector %u\n", source_format->name, lba);
            ok = 0;
            break;
        }
        if (!target_format->write_sector(target, lba, buffer)) {
            progress_clear(&progress);
            fprintf(stderr, "Failed to write %s sector %u\n", target_format->name, lba);
            ok = 0;
            break;
        }
        if (lba == end_lba) break;
        if ((lba - start_lba) % 128 == 127) progress_update(&progress, (uint64_t)lba - start_lba + 1);
    }
    fclose(source);
    if (fclose(target) != 0) {
        progress_clear(&progress);
        perror("Failed to finish writing target image");
        return 0;
    }
    if (!ok) return 0;
    progress_finish(&progress);
    int color = platform_stdout_color();
    const char* cyan = platform_color(color, ISO_TOOL_ANSI_CYAN);
    const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);
    printf("%sSuccessfully copied%s %" PRIu64 " sector%s from '%s%s%s' to '%s%s%s' (LBA %u-%u)\n",
           platform_color(color, ISO_TOOL_ANSI_GREEN), reset, count, count == 1 ? "" : "s",
           cyan, source_path, reset, cyan, target_path, reset, start_lba, end_lba);
    return 1;
}
