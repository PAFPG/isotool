#include "commands.h"
#include "platform.h"
#include "image_io.h"

#include <stdlib.h>

static void display_hex_dump(const uint8_t* buffer, size_t size) {
    for (size_t i = 0; i < size; i += 16) {
        printf("%08zx  ", i);
        for (size_t j = 0; j < 16 && i + j < size; j++) {
            printf("%02x ", buffer[i + j]);
        }
        printf(" ");
        for (size_t j = 0; j < 16 && i + j < size; j++) {
            char c = buffer[i + j];
            printf("%c", (c >= 32 && c <= 126) ? c : '.');
        }
        printf("\n");
    }
}

int cmd_dump(const CommandContext* ctx) {
    FILE* iso_file = fopen(ctx->argv[2], "rb");
    if (!iso_file) {
        perror("Error opening ISO file");
        return 1;
    }
    uint32_t sector_number = atoi(ctx->argv[3]);

    // Read and display the requested sector
    uint8_t sector_data[BIN_XA_FORM2_SIZE];
    size_t size = SECTOR_SIZE;
    if (ctx->format == &bin_format) {
        size = bin_read_payload(iso_file, sector_number, sector_data);
        if (!size) {
            fprintf(stderr, "Failed to read BIN sector %u\n", sector_number);
            fclose(iso_file);
            return 1;
        }
    } else read_sector(ctx->format, iso_file, sector_number, sector_data);

    int color = platform_stdout_color();
    printf("\n%sHex dump of sector %u:%s\n", platform_color(color, ISO_TOOL_ANSI_BRIGHT_BLUE),
           sector_number, platform_color(color, ISO_TOOL_ANSI_RESET));
    display_hex_dump(sector_data, size);
    fclose(iso_file);
    return 0;
}
