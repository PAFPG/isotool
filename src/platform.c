#include "platform.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <io.h>
#include <share.h>
#include <windows.h>
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#else
#include <strings.h>
#include <unistd.h>
#endif

int platform_seek(FILE* file, int64_t offset, int origin) {
#ifdef _WIN32
    return _fseeki64(file, offset, origin);
#else
    return fseeko(file, offset, origin);
#endif
}

int64_t platform_file_size(FILE* file) {
#ifdef _WIN32
    return _filelengthi64(_fileno(file));
#else
    struct stat st;
    return fstat(fileno(file), &st) == 0 ? st.st_size : -1;
#endif
}

int platform_casecmp(const char* lhs, const char* rhs) {
#ifdef _WIN32
    return _stricmp(lhs, rhs);
#else
    return strcasecmp(lhs, rhs);
#endif
}

int platform_stdout_is_terminal(void) {
#ifdef _WIN32
    DWORD mode;
    return GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode) != 0;
#else
    return isatty(STDOUT_FILENO);
#endif
}

int platform_stdout_color(void) {
#ifdef _WIN32
    DWORD mode;
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    return output != INVALID_HANDLE_VALUE && GetConsoleMode(output, &mode) &&
           SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
    return isatty(STDOUT_FILENO);
#endif
}

FILE* platform_create_new(const char* path) {
#ifdef _WIN32
    int fd = _open(path, _O_BINARY | _O_WRONLY | _O_CREAT | _O_EXCL, _S_IREAD | _S_IWRITE);
    if (fd < 0) return NULL;
    FILE* file = _fdopen(fd, "wb");
#else
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) return NULL;
    FILE* file = fdopen(fd, "wb");
#endif
    if (!file) {
        int error = errno;
#ifdef _WIN32
        _close(fd);
#else
        close(fd);
#endif
        remove(path);
        errno = error;
    }
    return file;
}

FILE* platform_open_strip_input(const char* path) {
#ifdef _WIN32
    return _fsopen(path, "rb", _SH_DENYWR);
#else
    return fopen(path, "rb");
#endif
}

FILE* platform_open_strip_output(FILE* input, const char* path) {
#ifdef _WIN32
    (void)input;  // The input's sharing mode prevents reopening it for writing.
    return fopen(path, "wb");
#else
    // Compare the opened files before truncating, including hard link and symlink aliases.
    int fd = open(path, O_CREAT | O_WRONLY, 0666);
    if (fd < 0) return NULL;
    struct stat src, dst;
    if (fstat(fileno(input), &src) == 0 && fstat(fd, &dst) == 0) {
        if (src.st_dev == dst.st_dev && src.st_ino == dst.st_ino) {
            errno = EINVAL;
        } else if (ftruncate(fd, 0) == 0) {
            FILE* output = fdopen(fd, "wb");
            if (output) return output;
        }
    }
    int error = errno;
    close(fd);
    errno = error;
    return NULL;
#endif
}
