#ifndef ISOTOOL_PLATFORM_H
#define ISOTOOL_PLATFORM_H

#include <stdint.h>
#include <stdio.h>

int platform_seek(FILE* file, int64_t offset, int origin);
int64_t platform_file_size(FILE* file);
int platform_casecmp(const char* lhs, const char* rhs);
int platform_stdout_is_terminal(void);
int platform_stdout_color(void);

#define ISO_TOOL_ANSI_BRIGHT_BLUE "\x1b[94m"
#define ISO_TOOL_ANSI_CYAN "\x1b[36m"
#define ISO_TOOL_ANSI_YELLOW "\x1b[33m"
#define ISO_TOOL_ANSI_GREEN "\x1b[32m"
#define ISO_TOOL_ANSI_RED "\x1b[31m"
#define ISO_TOOL_ANSI_RESET "\x1b[0m"

static inline const char* platform_color(int enabled, const char* color) {
    return enabled ? color : "";
}
FILE* platform_create_new(const char* path);
FILE* platform_open_strip_input(const char* path);
FILE* platform_open_strip_output(FILE* input, const char* path);

#endif
