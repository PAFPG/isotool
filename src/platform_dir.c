#include "platform_dir.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

char* platform_join_path(const char* directory, const char* name) {
    size_t base = strlen(directory), tail = strlen(name);
    int add_separator = base && directory[base - 1] != '/';
#ifdef _WIN32
    char separator = '\\';
    if (base && (directory[base - 1] == '\\' || (base == 2 && directory[1] == ':')))
        add_separator = 0;
#else
    char separator = '/';
#endif
    if (base > SIZE_MAX - 1 - add_separator || tail > SIZE_MAX - base - 1 - add_separator)
        return NULL;
    char* path = malloc(base + add_separator + tail + 1);
    if (path) {
        memcpy(path, directory, base);
        if (add_separator) path[base++] = separator;
        memcpy(path + base, name, tail + 1);
    }
    return path;
}

static int dot_entry(const char* name) {
    return strcmp(name, ".") == 0 || strcmp(name, "..") == 0;
}

#ifdef _WIN32
struct PlatformDir {
    HANDLE handle;
    WIN32_FIND_DATAA data;
    int first;
};

PlatformDir* platform_dir_open(const char* path) {
    if (!*path) return NULL;
    char* pattern = platform_join_path(path, "*");
    if (!pattern) return NULL;
    PlatformDir* dir = malloc(sizeof(*dir));
    if (dir) {
        dir->first = 1;
        dir->handle = FindFirstFileA(pattern, &dir->data);
        if (dir->handle == INVALID_HANDLE_VALUE && GetLastError() != ERROR_FILE_NOT_FOUND) {
            free(dir);
            dir = NULL;
        }
    }
    free(pattern);
    return dir;
}

int platform_dir_next(PlatformDir* dir, const char** name, int* is_directory) {
    if (dir->handle == INVALID_HANDLE_VALUE) return 0;
    for (;;) {
        if (!dir->first && !FindNextFileA(dir->handle, &dir->data))
            return GetLastError() == ERROR_NO_MORE_FILES ? 0 : -1;
        dir->first = 0;
        DWORD attrs = dir->data.dwFileAttributes;
        if (dot_entry(dir->data.cFileName) || (attrs & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)))
            continue;
        *name = dir->data.cFileName;
        *is_directory = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
        return 1;
    }
}

void platform_dir_close(PlatformDir* dir) {
    if (dir->handle != INVALID_HANDLE_VALUE) FindClose(dir->handle);
    free(dir);
}
#else
struct PlatformDir {
    DIR* stream;
};

PlatformDir* platform_dir_open(const char* path) {
    PlatformDir* dir = malloc(sizeof(*dir));
    if (!dir) return NULL;
    int fd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd >= 0) {
        dir->stream = fdopendir(fd);
        if (dir->stream) return dir;
        close(fd);
    }
    free(dir);
    return NULL;
}

int platform_dir_next(PlatformDir* dir, const char** name, int* is_directory) {
    for (;;) {
        errno = 0;
        struct dirent* entry = readdir(dir->stream);
        if (!entry) return errno ? -1 : 0;
        if (dot_entry(entry->d_name)) continue;
        struct stat st;
        if (fstatat(dirfd(dir->stream), entry->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0)
            return -1;
        if (!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode)) continue;
        *name = entry->d_name;
        *is_directory = S_ISDIR(st.st_mode);
        return 1;
    }
}

void platform_dir_close(PlatformDir* dir) {
    closedir(dir->stream);
    free(dir);
}
#endif
