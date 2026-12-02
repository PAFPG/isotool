#ifndef ISO_COMMANDS_H
#define ISO_COMMANDS_H

#include "directory.h"

typedef struct {
    int argc;
    char** argv;
    const ImageFormat* format;
    DirectoryIndex* directory;
} CommandContext;

typedef int CommandHandler(const CommandContext*);

CommandHandler cmd_info, cmd_dir, cmd_find_file, cmd_dump, cmd_isopuzzle;
CommandHandler cmd_verify, cmd_bin2iso, cmd_empty, cmd_import_file, cmd_import_dir;
CommandHandler cmd_export_file, cmd_copy_sectors, cmd_hash, cmd_strip, cmd_compare;
CommandHandler validate_dir, validate_isopuzzle, validate_verify, validate_bin2iso, validate_compare;

#endif
