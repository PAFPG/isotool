#include "commands.h"

int validate_verify(const CommandContext* ctx) {
    if (ctx->argc != 3 || !ctx->format->verify) {
        fprintf(stderr, "Usage: %s verify <iso|bin> (for ISO flag files use isopuzzle)\n", ctx->argv[0]);
        return 1;
    }
    return 0;
}

int cmd_verify(const CommandContext* ctx) {
    return !ctx->format->verify(ctx->argv[2]);
}
