#include <stdlib.h>

#include "commands.h"
#include "file_ops.h"

int cmd_export_file(const CommandContext* ctx) {
    export_file_by_sector(ctx->format, ctx->directory, ctx->argv[2],
                          (uint32_t)atoi(ctx->argv[3]), ctx->argv[4]);
    return 0;
}
