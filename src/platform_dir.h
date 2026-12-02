#ifndef ISO_PLATFORM_DIR_H
#define ISO_PLATFORM_DIR_H

typedef struct PlatformDir PlatformDir;

/* Returns a newly allocated native path, or NULL on failure. */
char* platform_join_path(const char* directory, const char* name);
PlatformDir* platform_dir_open(const char* path);
/* 1: regular file or directory; 0: end; -1: error. The name is borrowed
   until the next call or until the iterator is closed. */
int platform_dir_next(PlatformDir* dir, const char** name, int* is_directory);
void platform_dir_close(PlatformDir* dir);

#endif
