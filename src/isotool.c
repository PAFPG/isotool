#include "cli.h"

#include <string.h>

int main(int argc, char* argv[]) {
    if (argc == 2 &&
        (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
        print_usage(argv[0]);
        return 0;
    }

    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        print_build_info();
        return 0;
    }

    const Command* command = argc > 1 ? find_command(argv[1]) : NULL;
    DirectoryIndex directory = {0};
    CommandContext ctx = {argc, argv, argc >= 3 ? detect_file_format(argv[2]) : &iso_format, &directory};
    if (command && command->validate) {
        int status = command->validate(&ctx);
        if (status) return status;
    }
    if (argc < 3) {
        print_usage(argv[0]);
        return 1;
    }

    if (command) {
        if (command->needs_directory && !load_directory(&directory, ctx.format, argv[2])) return 1;
        if (argc >= command->min_argc && argc <= command->max_argc) {
            int status = command->run(&ctx);
            free_directory_entries(&directory);
            return status;
        }
        free_directory_entries(&directory);
    }
    printf("Unknown command: %s\n", argv[1]);
    return 0;
}
