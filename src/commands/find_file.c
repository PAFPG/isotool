#include "commands.h"
#include "platform.h"

#include <stdlib.h>

int cmd_find_file(const CommandContext* ctx) {
    uint32_t sector_number = atoi(ctx->argv[3]);

    DirectoryEntry* entry = find_file_by_sector(ctx->directory, sector_number);
    int color = platform_stdout_color();
    const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);
    if (entry) {
        printf("\nSector %u belongs to: %s%s%s\n", sector_number, platform_color(color, ISO_TOOL_ANSI_CYAN), entry->path, reset);
    } else {
        printf("\nSector %u %sdoes not belong to any file.%s\n", sector_number, platform_color(color, ISO_TOOL_ANSI_YELLOW), reset);
    }
    return 0;
}
