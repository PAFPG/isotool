#include "platform.h"
#include "commands.h"
#include "image_io.h"
#include "progress.h"

#include <string.h>

static int remove_iso_padding(const ImageFormat* format, const char* path, const char* output_path) {
    FILE* input = platform_open_strip_input(path);
    if (!input) {
        perror("Failed to open image");
        return 0;
    }
    uint8_t pvd[SECTOR_SIZE];
    read_sector(format, input, PVD_START_SECTOR, pvd);
    if (memcmp(pvd, "\x01" PVD_IDENTIFIER, 6) != 0) {
        fprintf(stderr, "Invalid Primary Volume Descriptor\n");
        fclose(input);
        return 0;
    }
    uint32_t sectors = *(uint32_t*)(pvd + 80);
    uint16_t block_size = *(uint16_t*)(pvd + 128);
    if (format != &iso_format && block_size != SECTOR_SIZE) {
        fprintf(stderr, "Unsupported logical block size: %u bytes\n", block_size);
        fclose(input);
        return 0;
    }
    uint64_t remaining = (uint64_t)sectors * (format == &iso_format ? block_size : format->sector_size);
    int64_t size = platform_file_size(input);
    if (size < 0 || (uint64_t)size < remaining || fseek(input, 0, SEEK_SET) != 0) {
        fprintf(stderr, "Image is truncated or unreadable\n");
        fclose(input);
        return 0;
    }
    if ((uint64_t)size == remaining) {
        printf("No padding found in the %s file.\n", format->name);
        fclose(input);
        return 1;
    }
    FILE* output = platform_open_strip_output(input, output_path);
    if (!output) {
        perror("Failed to create stripped image");
        fclose(input);
        return 0;
    }
    const uint64_t total = remaining;
    Progress progress = progress_start("Stripping padding", total);
    uint8_t buffer[65536];
    while (remaining) {
        size_t n = remaining < sizeof(buffer) ? (size_t)remaining : sizeof(buffer);
        if (fread(buffer, 1, n, input) != n || fwrite(buffer, 1, n, output) != n) break;
        remaining -= n;
        progress_update(&progress, total - remaining);
    }
    fclose(input);
    if (fclose(output) != 0 || remaining) {
        progress_clear(&progress);
        fprintf(stderr, "Failed to copy unpadded image\n");
        remove(output_path);
        return 0;
    }
    progress_finish(&progress);
    int color = platform_stdout_color();
    const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);
    printf("%sUnpadded %s saved%s as %s%s%s.\n", platform_color(color, ISO_TOOL_ANSI_GREEN),
           format->name, reset, platform_color(color, ISO_TOOL_ANSI_CYAN), output_path, reset);
    return 1;
}

int cmd_strip(const CommandContext* ctx) {
    return !remove_iso_padding(ctx->format, ctx->argv[2], ctx->argv[3]);
}
