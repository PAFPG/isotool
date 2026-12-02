#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "commands.h"
#include "directory.h"
#include "file_ops.h"
#include "platform.h"
#include "platform_dir.h"

/* find_file_by_path uses a 4096-byte comparison buffer. */
#define ISO_PATH_CAPACITY 4096

static int import_directory_recursive(const CommandContext* ctx, const char* current_dir,
                                      char* iso_path, size_t prefix_len) {
    PlatformDir* dir = platform_dir_open(current_dir);
    if (!dir) {
        fprintf(stderr, "Error: Cannot open directory %s\n", current_dir);
        return 1;
    }

    const char* name;
    int is_directory, next, failed = 0;
    while ((next = platform_dir_next(dir, &name, &is_directory)) > 0) {
        size_t len = strlen(name);
        if (len + 1 >= ISO_PATH_CAPACITY - prefix_len) {
            fprintf(stderr, "Error: ISO path too long for '%s' in %s\n", name, current_dir);
            failed = 1;
            continue;
        }
        char* file_path = platform_join_path(current_dir, name);
        if (!file_path) {
            fprintf(stderr, "Error: Cannot allocate path for '%s' in %s\n", name, current_dir);
            failed = 1;
            break;
        }
        iso_path[prefix_len] = '/';
        memcpy(iso_path + prefix_len + 1, name, len + 1);
        normalize_non_ascii(iso_path + prefix_len + 1);
        if (is_directory) {
            if (import_directory_recursive(ctx, file_path, iso_path, prefix_len + 1 + len))
                failed = 1;
        } else {
            const DirectoryEntry* entry = find_file_by_path(ctx->directory, iso_path);
            if (entry) {
                import_matching_file(ctx->format, entry, ctx->argv[2], file_path, iso_path);
            } else {
                int color = platform_stdout_color();
                const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);
                printf("%sNot found in ISO%s: %s%s%s\n", platform_color(color, ISO_TOOL_ANSI_YELLOW),
                       reset, platform_color(color, ISO_TOOL_ANSI_CYAN), iso_path, reset);
            }
        }
        free(file_path);
    }
    if (next < 0) {
        fprintf(stderr, "Error: Cannot read directory %s\n", current_dir);
        failed = 1;
    }
    platform_dir_close(dir);
    return failed;
}

int cmd_import_dir(const CommandContext* ctx) {
    char iso_path[ISO_PATH_CAPACITY];
    printf("Importing files from directory: %s\n", ctx->argv[3]);
    printf("Into ISO: %s\n\n", ctx->argv[2]);
    if (import_directory_recursive(ctx, ctx->argv[3], iso_path, 0)) return 1;
    int color = platform_stdout_color();
    printf("\n%sDirectory import completed.%s\n", platform_color(color, ISO_TOOL_ANSI_GREEN),
           platform_color(color, ISO_TOOL_ANSI_RESET));
    return 0;
}
