#include <stdio.h>
#include <stdlib.h>

#include "commands.h"
#include "file_ops.h"

int cmd_copy_sectors(const CommandContext* ctx) {
    uint32_t start_lba = (uint32_t)atoi(ctx->argv[4]);
    uint32_t end_lba = ctx->argc == 5 ? start_lba : (uint32_t)atoi(ctx->argv[5]);
    if (end_lba < start_lba) {
        fprintf(stderr, "Error: End LBA (%u) cannot be less than start LBA (%u)\n",
                end_lba, start_lba);
        return 1;
    }
    return !copy_sectors(ctx->format, ctx->argv[2], ctx->argv[3], start_lba, end_lba);
}
