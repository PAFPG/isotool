#include "platform.h"
#include "cli.h"
#include <version.h>
#include <limits.h>
#include <string.h>

void print_build_info(void) {
    int color_enabled = platform_stdout_color();

    printf("%sISO Tool v" VERSION_STRING " build %d (" COMPILE_DATE
           "), " BUILD_FLAVOR " compilation [" COMPILER_NAME "; " ARCHITECTURE
           "; " OPTIMIZATION "], MIT License%s\n",
           platform_color(color_enabled, ISO_TOOL_ANSI_YELLOW), VERSION,
           platform_color(color_enabled, ISO_TOOL_ANSI_RESET));
}

static const Command commands[] = {
  {"bin2iso", "<bin> <new-iso>", "extract Mode 1 and XA Form 1 payloads; omit padding containing XA Form 2", 4, 4, 0, validate_bin2iso, cmd_bin2iso},
  {"compare", "<image-a> <image-b>", "compare ISO or BIN sector payloads by LBA", 4, 4, 0, validate_compare, cmd_compare},
  {"copy-sectors", "<src> <dst> <lba> [end]", "copy logical sectors between images", 5, 6, 0, NULL, cmd_copy_sectors},
  {"dir", "<file> [--offset|--hex-offset]", "display ISO directories and files info", 3, 4, 1, validate_dir, cmd_dir},
  {"dump", "<file> <lba>", "display a hexadecimal sector dump", 4, 4, 0, NULL, cmd_dump},
  {"empty", "<file>", "list empty sectors and affected files", 3, 3, 1, NULL, cmd_empty},
  {"export-file", "<file> <lba> <file>", "export a file from an image", 5, 5, 1, NULL, cmd_export_file},
  {"find-file", "<file> <lba>", "find the file containing a sector", 4, 4, 1, NULL, cmd_find_file},
  {"hash", "<file>", "calculate MD5 hashes for padded and unpadded ISO", 3, 3, 0, NULL, cmd_hash},
  {"import-dir", "<file> <directory>", "import matching files recursively", 4, 4, 1, NULL, cmd_import_dir},
  {"import-file", "<file> <file> <lba>", "replace a file in an image", 5, 5, 1, NULL, cmd_import_file},
  {"info", "<file>", "display ISO 9660 volume information and BIN sector modes", 3, INT_MAX, 0, NULL, cmd_info},
  {"isopuzzle", "<iso> <flg> [--verify]", "list flagged sectors using IsoPuzzle .flg file and affected files", 4, 5, 1, validate_isopuzzle, cmd_isopuzzle},
  {"strip", "<file> <unpadded_file>", "remove padding and keep the original sector format", 4, 4, 0, NULL, cmd_strip},
  {"verify", "<iso|bin>", "verify ISO 9660 structure and raw BIN sectors (Mode 1, Mode 2 XA Form 1/2)", 3, 3, 0, validate_verify, cmd_verify},
};

const Command* find_command(const char* name) {
    for (size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i) {
        if (strcmp(name, commands[i].name) == 0) return &commands[i];
    }
    return NULL;
}

void print_usage(const char* program_name) {
    int color_enabled = platform_stdout_color();

    printf("%s", platform_color(color_enabled, ISO_TOOL_ANSI_BRIGHT_BLUE));
    printf(
        " ___  _   ___ ___  ___\n"
        "| _ \\/_\\ | __| _ \\/ __|\n"
        "|  _/ _ \\| _||  _/ (_ |\n"
        "|_|/_/ \\_\\_| |_|  \\___|.pl proudly presents\n\n");
    printf("%s", platform_color(color_enabled, ISO_TOOL_ANSI_RESET));

    print_build_info();
    printf(
        "Vibe-coded by ZeeWolf (zeewolf16@gmail.com) of Polish Amiga Floppy "
        "Preservation Group\n\n");
    printf("%sInspect and modify ISO 9660 disk images.%s\n\n",
           platform_color(color_enabled, ISO_TOOL_ANSI_GREEN),
           platform_color(color_enabled, ISO_TOOL_ANSI_RESET));

    printf("Usage:\n");
    printf("  %s <command> <command_params>\n\n", program_name);
    printf("Commands:\n\n");
    for (size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i) {
        char usage[128];
        snprintf(usage, sizeof(usage), "%s %s", commands[i].name, commands[i].args);
        printf("  %s%-39s%s - %s\n", platform_color(color_enabled, ISO_TOOL_ANSI_BRIGHT_BLUE),
               usage, platform_color(color_enabled, ISO_TOOL_ANSI_RESET), commands[i].description);
    }
    printf("\nOptions:\n\n");
    printf("  --help          Show this help message\n");
    printf("  --version       Show version and build metadata\n");
}
