#include "commands.h"
#include "platform.h"
#include "image_io.h"

#include <inttypes.h>
#include <string.h>

typedef enum
{
    DIR_LOC_LBA = 0,
    DIR_LOC_OFFSET_DEC,
    DIR_LOC_OFFSET_HEX
} DirLocationMode;

static DirLocationMode location_mode(const CommandContext* ctx) {
    if (ctx->argc == 3) return DIR_LOC_LBA;
    return strcmp(ctx->argv[3], "--offset") == 0 ? DIR_LOC_OFFSET_DEC : DIR_LOC_OFFSET_HEX;
}

int validate_dir(const CommandContext* ctx) {
    if (ctx->argc == 3) return 0;
    if (ctx->argc == 4) {
        if (strcmp(ctx->argv[3], "--offset") == 0 || strcmp(ctx->argv[3], "--hex-offset") == 0) return 0;
        fprintf(stderr, "Unknown option for dir: %s\n", ctx->argv[3]);
    }
    fprintf(stderr, "Usage: %s dir <file> [--offset|--hex-offset]\n", ctx->argv[0]);
    return 1;
}

int cmd_dir(const CommandContext* ctx) {
    DirLocationMode loc_mode = location_mode(ctx);
    FILE* image = NULL;
    if (loc_mode != DIR_LOC_LBA && ctx->format == &bin_format) {
        image = fopen(ctx->argv[2], "rb");
        if (!image) { perror(ctx->argv[2]); return 1; }
    }
    size_t   total_files = 0;
    size_t   total_dirs = 0;
    uint64_t total_size = 0;

    int color = platform_stdout_color();
    const char* blue = platform_color(color, ISO_TOOL_ANSI_BRIGHT_BLUE);
    const char* cyan = platform_color(color, ISO_TOOL_ANSI_CYAN);
    const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);
    printf("\n%sDirectory Contents:%s\n", blue, reset);
    for (size_t i = 0; i < ctx->directory->count; i++) {
        const DirectoryEntry* entry = &ctx->directory->entries[i];

        uint64_t start_off = 0, end_off = 0;
        if (loc_mode != DIR_LOC_LBA &&
            (!lba_to_file_offset(ctx->format, image, entry->start_lba, &start_off) ||
             (!entry->is_directory && entry->start_lba != entry->end_lba &&
              !lba_to_file_offset(ctx->format, image, entry->end_lba, &end_off)))) {
            fprintf(stderr, "Cannot determine payload offset for %s\n", entry->path);
            if (image) fclose(image);
            return 1;
        }
        if (entry->is_directory) {
            total_dirs++;
            if (loc_mode == DIR_LOC_LBA) {
                printf("[DIR]  %s%-40s%s Start LBA: %u\n", cyan, entry->path, reset, entry->start_lba);
            } else {
                if (loc_mode == DIR_LOC_OFFSET_HEX) {
                    printf("[DIR]  %s%-40s%s Start offset: 0x%" PRIX64 "\n", cyan, entry->path, reset,
                           start_off);
                } else {
                    printf("[DIR]  %s%-40s%s Start offset: %" PRIu64 "\n", cyan, entry->path, reset,
                           start_off);
                }
            }
        } else {
            total_files++;
            total_size += entry->size;

            if (loc_mode == DIR_LOC_LBA) {
                if (entry->start_lba == entry->end_lba) {
                    printf("[FILE] %s%-40s%s Size: %u bytes, LBA: %u\n", cyan, entry->path, reset,
                           entry->size, entry->start_lba);
                } else {
                    printf("[FILE] %s%-40s%s Size: %u bytes, LBA: %u-%u\n", cyan, entry->path, reset,
                           entry->size, entry->start_lba, entry->end_lba);
                }
            } else {
                if (entry->start_lba == entry->end_lba) {
                    if (loc_mode == DIR_LOC_OFFSET_HEX) {
                        printf("[FILE] %s%-40s%s Size: %u bytes, Offset: 0x%" PRIX64 "\n", cyan, entry->path, reset, entry->size, start_off);
                    } else {
                        printf("[FILE] %s%-40s%s Size: %u bytes, Offset: %" PRIu64 "\n", cyan, entry->path, reset, entry->size, start_off);
                    }
                } else {
                    if (loc_mode == DIR_LOC_OFFSET_HEX) {
                        printf("[FILE] %s%-40s%s Size: %u bytes, Offset: 0x%" PRIX64
                               "-0x%" PRIX64 "\n", cyan, entry->path, reset, entry->size, start_off, end_off);
                    } else {
                        printf("[FILE] %s%-40s%s Size: %u bytes, Offset: %" PRIu64 "-%" PRIu64
                               "\n", cyan, entry->path, reset, entry->size, start_off, end_off);
                    }
                }
            }
        }
    }
    printf(
        "\nSummary:\n  Total files: %zu\n  Total directories: %zu\n  Total size: "
        "%" PRIu64 " bytes\n",
        total_files, total_dirs, total_size);
    if (image) fclose(image);
    return 0;
}
