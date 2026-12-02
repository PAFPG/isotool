#include "commands.h"

int validate_bin2iso(const CommandContext* ctx) {
    if (ctx->argc != 4 || ctx->format != &bin_format) {
        fprintf(stderr, "Usage: %s bin2iso <bin> <new-iso>\n", ctx->argv[0]);
        return 1;
    }
    return 0;
}

int cmd_bin2iso(const CommandContext* ctx) {
    return !bin_to_iso(ctx->argv[2], ctx->argv[3]);
}
