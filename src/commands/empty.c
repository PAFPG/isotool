#include "commands.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "directory.h"
#include "image_io.h"
#include "scan_helpers.h"
#include "volume.h"
#include "platform.h"
#include "progress.h"

// Function to find and display empty sectors and affected files
static int display_empty_sectors(const ImageFormat* format, const DirectoryIndex* directory,
                                  const char* iso_path) {
    FILE* iso_file = fopen(iso_path, "rb");
    if (!iso_file) {
        perror("Failed to open ISO file");
        return 0;
    }

    uint8_t pvd[SECTOR_SIZE];
    read_sector(format, iso_file, PVD_START_SECTOR, pvd);
    if (pvd[0] != 1 || strncmp((char*)&pvd[1], "CD001", 5) != 0) {
        fprintf(stderr, "Invalid Primary Volume Descriptor\n");
        fclose(iso_file);
        return 0;
    }

    uint32_t total_sectors = *((uint32_t*)(pvd + 80));

    printf("\nEmpty Sectors (All Zeros) and Corresponding Files:\n");
    printf("Scanning %u sectors...\n", total_sectors);

    ScanPaths affected = {0};
    uint32_t empty_sectors_count = 0;

    enum { BATCH_SECTORS = 128 };
    uint8_t* batch = malloc((size_t)BATCH_SECTORS * format->sector_size);
    if (!batch || platform_seek(iso_file, 0, SEEK_SET) != 0) {
        perror("Cannot prepare image scan");
        free(batch);
        fclose(iso_file);
        return 0;
    }
    int color = platform_stdout_color(), ok = 1;
    const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);
    Progress progress = progress_start("Scanning for empty sectors", total_sectors);
    for (uint32_t sector = 0; sector < total_sectors;) {
        uint32_t first = sector, count = total_sectors - sector;
        if (count > BATCH_SECTORS) count = BATCH_SECTORS;
        size_t bytes = fread(batch, 1, (size_t)count * format->sector_size, iso_file);
        uint32_t available = (uint32_t)(bytes / format->sector_size);
        if (format == &bin_format && bytes % format->sector_size) ++available;
        for (uint32_t i = 0; i < available; ++i, ++sector) {
            const uint8_t* payload = batch + (size_t)i * format->sector_size;
            size_t payload_size = SECTOR_SIZE;
            if (format == &bin_format) {
                size_t raw_size = bytes - (size_t)i * format->sector_size;
                if (raw_size > format->sector_size) raw_size = format->sector_size;
                payload = bin_sector_payload(payload, raw_size, &payload_size);
                if (!payload) break;
            }
            size_t j = 0;
            while (j < payload_size && payload[j] == 0) ++j;
            if (j != payload_size) continue;
            ++empty_sectors_count;
            progress_clear(&progress);
            printf("Sector %u: %sEMPTY%s | ", sector, platform_color(color, ISO_TOOL_ANSI_YELLOW), reset);
            const DirectoryEntry* entry = find_file_by_sector(directory, sector);
            if (entry) {
                printf("File/Dir: %s%s%s\n", platform_color(color, ISO_TOOL_ANSI_CYAN), entry->path, reset);
                remember_path(&affected, entry->path);
            } else {
                puts("No file found (unused space)");
            }
        }
        if (sector != first + count || ferror(iso_file)) {
            progress_clear(&progress);
            fprintf(stderr, "Failed to read %s sector %u\n", format->name, sector);
            ok = 0;
            break;
        }
        progress_update(&progress, sector);
    }
    free(batch);
    if (ok) {
        progress_finish(&progress);
        printf("\nEmpty Sectors Summary:\n");
        printf("  Total sectors scanned: %u\n", total_sectors);
        printf("  Empty sectors found: %u\n", empty_sectors_count);
        print_scan_paths(&affected, "Summary of Affected Files with Empty Sectors:");
        if (!affected.count) printf("  No files affected by empty sectors.\n");
    }
    free(affected.items);
    fclose(iso_file);
    return ok;
}

int cmd_empty(const CommandContext* ctx) {
    display_iso_info(ctx->format, ctx->argv[2]);
    return !display_empty_sectors(ctx->format, ctx->directory, ctx->argv[2]);
}
