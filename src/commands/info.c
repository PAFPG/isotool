#include "commands.h"
#include "volume.h"

int cmd_info(const CommandContext* ctx) {
    if (ctx->format == &bin_format && !bin_print_sector_modes(ctx->argv[2])) return 1;
    display_iso_info(ctx->format, ctx->argv[2]);
    return 0;
}
