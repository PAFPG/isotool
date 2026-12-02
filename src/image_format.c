#include "platform.h"
#include "image_format.h"

#include <string.h>

const ImageFormat* detect_file_format(const char* path) {
    static const ImageFormat* const formats[] = {&iso_format, &bin_format};
    const char* dot = strrchr(path, '.');
    if (dot) {
        for (size_t i = 0; i < sizeof(formats) / sizeof(formats[0]); ++i) {
            const ImageFormat* format = formats[i];
            if (platform_casecmp(dot + 1, format->extension) == 0) {
                int color = platform_stdout_color();
                printf("Detected %s%s%s format (sector size: %u bytes)\n",
                       platform_color(color, ISO_TOOL_ANSI_BRIGHT_BLUE), format->name,
                       platform_color(color, ISO_TOOL_ANSI_RESET), format->sector_size);
                return format;
            }
        }
        int color = platform_stdout_color();
        printf("%sUnknown extension '%s'%s, assuming ISO format (sector size: %d bytes)\n",
               platform_color(color, ISO_TOOL_ANSI_YELLOW), dot + 1,
               platform_color(color, ISO_TOOL_ANSI_RESET), ISO_SECTOR_SIZE);
    }
    return &iso_format;
}
