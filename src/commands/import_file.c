#include <stdlib.h>

#include "commands.h"
#include "file_ops.h"

int cmd_import_file(const CommandContext* ctx) {
    import_file_by_sector(ctx->format, ctx->directory, ctx->argv[2], ctx->argv[3],
                          (uint32_t)atoi(ctx->argv[4]));
    return 0;
}
