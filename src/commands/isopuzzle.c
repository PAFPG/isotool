#include "platform.h"
#include "commands.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "directory.h"
#include "image_io.h"
#include "scan_helpers.h"
#include "volume.h"

// Structure to hold parsed flag file information
typedef struct
{
    uint32_t total_sectors;  // Total number of sectors on the CD
    uint32_t block_size;     // Block size
    uint32_t read;           // Number of sectors successfully read
    uint32_t errors;         // Number of errors
    uint8_t* bit_data;       // Bit array: 0 = OK, 1 = BAD
} FlagFileData;

static FlagFileData* read_flag_file(const char* filename) {
    FILE* file = fopen(filename, "rb");
    if (!file) {
        perror("Error opening flag file");
        return NULL;
    }

    // Allocate memory for the structure
    FlagFileData* flag_data = (FlagFileData*)malloc(sizeof(FlagFileData));
    if (!flag_data) {
        perror("Error allocating memory for flag file data");
        fclose(file);
        return NULL;
    }

    // Read metadata (20 bytes)
    fread(&flag_data->total_sectors, sizeof(uint32_t), 1, file);
    fread(&flag_data->block_size, sizeof(uint32_t), 1, file);
    fread(&flag_data->read, sizeof(uint32_t), 1, file);
    fread(&flag_data->errors, sizeof(uint32_t), 1, file);

    // Skip unused bytes (52 bytes total - 20 already read)
    fseek(file, 52 - 20, SEEK_CUR);

    // Allocate memory for the bit array
    size_t bit_array_size =
        (flag_data->total_sectors + 7) / 8;  // Round up to nearest byte
    flag_data->bit_data = (uint8_t*)malloc(bit_array_size);
    if (!flag_data->bit_data) {
        perror("Error allocating memory for bit array");
        free(flag_data);
        fclose(file);
        return NULL;
    }

    // Read the bit array
    fread(flag_data->bit_data, 1, bit_array_size, file);

    fclose(file);
    return flag_data;
}

static void display_flag_file(const FlagFileData* flag_data) {
    printf("\nIsoPuzzle File Summary:\n");
    printf("  Total Sectors:    %u\n", flag_data->total_sectors);
    printf("  Block Size:       %u bytes\n", flag_data->block_size);
    printf("  Good Sectors:     %u\n", flag_data->read);

    // Count and display the number of bad sectors
    size_t bad_count = 0;
    for (size_t i = 0; i < flag_data->total_sectors; i++) {
        size_t byte_index = i / 8;
        size_t bit_index = i % 8;
        if (flag_data->bit_data[byte_index] & (1 << bit_index)) {
            bad_count++;
        }
    }
    printf("  Bad Sectors:      %zu\n", bad_count);
    printf("  Read Errors:      %u\n", flag_data->errors);
}

static int is_sector_bad(const FlagFileData* flag_data, uint32_t sector) {
    if (sector >= flag_data->total_sectors) {
        fprintf(stderr, "Error: Sector out of range\n");
        return -1;  // Error: Sector out of range
    }
    size_t byte_index = sector / 8;
    size_t bit_index = sector % 8;
    return (flag_data->bit_data[byte_index] & (1 << bit_index)) !=
           0;  // 1 if bad, 0 if good
}

static void free_flag_file(FlagFileData* flag_data) {
    if (flag_data) {
        free(flag_data->bit_data);
        free(flag_data);
    }
}

// Function to display the bad sectors and affected files
static void display_bad_sectors(const ImageFormat* format, const DirectoryIndex* directory,
                                const FlagFileData* flag_data, int verify, const char* iso_path) {
    printf("\nBad Sectors and Corresponding Files:\n");

    int color = platform_stdout_color();
    const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);
    const char* path_color = platform_color(color, ISO_TOOL_ANSI_CYAN);
    const char* bad_color = platform_color(color, ISO_TOOL_ANSI_RED);
    const char* fixed_color = platform_color(color, ISO_TOOL_ANSI_GREEN);
    ScanPaths affected = {0};
    ScanPaths fixed = {0};
    uint32_t fixed_sectors_count = 0;

    FILE* iso_file = NULL;
    if (verify) {
        iso_file = fopen(iso_path, "rb");
        if (!iso_file) {
            fprintf(
                stderr,
                "Warning: Cannot open ISO file for verification, verify disabled\n");
            verify = 0;
        }
    }

    // Iterate over all sectors in the flag file
    for (uint32_t sector = 0; sector < flag_data->total_sectors; sector++) {
        // Check if this sector is bad
        if (is_sector_bad(flag_data, sector)) {
            int is_fixed = 0;

            // If verify mode is on, check if sector is actually empty
            if (verify) {
                uint8_t sector_data[SECTOR_SIZE];
                read_sector(format, iso_file, sector, sector_data);

                if (!is_sector_empty(sector_data)) {
                    is_fixed = 1;
                    fixed_sectors_count++;
                }
            }

            // Find the corresponding file/directory for this bad sector
            const DirectoryEntry* entry = find_file_by_sector(directory, sector);
            if (entry) {
                // Display sector info and file/directory
                if (is_fixed) {
                    printf("LBA %u: %sFIXED%s | File/Dir: %s%s%s\n", sector, fixed_color, reset, path_color, entry->path, reset);
                    remember_path(&fixed, entry->path);
                } else {
                    printf("LBA %u: %sBAD%s | File/Dir: %s%s%s\n", sector, bad_color, reset, path_color, entry->path, reset);
                    remember_path(&affected, entry->path);
                }
            } else {
                // If no file is found for this sector, just print the sector status
                if (is_fixed) {
                    printf("LBA %u: %sFIXED%s | No file found\n", sector, fixed_color, reset);
                } else {
                    printf("LBA %u: %sBAD%s | No file found\n", sector, bad_color, reset);
                }
            }
        }
    }

    if (iso_file) {
        fclose(iso_file);
    }

    print_scan_paths(&affected, "Summary of Files with BAD Sectors:");
    if (verify && fixed.count) {
        print_scan_paths(&fixed, "Summary of Files with FIXED Sectors:");
        printf("\nTotal fixed sectors: %u\n", fixed_sectors_count);
    }
    free(affected.items);
    free(fixed.items);
}

int validate_isopuzzle(const CommandContext* ctx) {
    if (ctx->format != &iso_format) {
        fprintf(stderr, "Error: isopuzzle is not supported for BIN images.\n");
        return 1;
    }
    if ((ctx->argc != 4 && ctx->argc != 5) ||
        (ctx->argc == 5 && strcmp(ctx->argv[4], "--verify") != 0)) {
        fprintf(stderr, "Usage: %s isopuzzle <iso> <flg> [--verify]\n", ctx->argv[0]);
        return 1;
    }
    return 0;
}

int cmd_isopuzzle(const CommandContext* ctx) {
    FlagFileData* flag_data = read_flag_file(ctx->argv[3]);
    if (!flag_data) {
        return 1;
    }

    display_iso_info(ctx->format, ctx->argv[2]);
    display_flag_file(flag_data);
    display_bad_sectors(ctx->format, ctx->directory, flag_data, ctx->argc == 5, ctx->argv[2]);
    free_flag_file(flag_data);
    return 0;
}
