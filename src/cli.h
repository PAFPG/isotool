#ifndef ISO_CLI_H
#define ISO_CLI_H

#include "commands/commands.h"

typedef struct {
    const char* name;
    const char* args;
    const char* description;
    int min_argc, max_argc;
    int needs_directory;
    CommandHandler* validate;
    CommandHandler* run;
} Command;

const Command* find_command(const char* name);
void print_usage(const char* program_name);
void print_build_info(void);

#endif
