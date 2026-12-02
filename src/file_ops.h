#ifndef FILE_OPS_H
#define FILE_OPS_H

#include <stdint.h>

#include "directory.h"
#include "image_format.h"

void import_file_by_sector(const ImageFormat* format, const DirectoryIndex* directory,
                           const char* image_path, const char* data_path, uint32_t lba);
void import_matching_file(const ImageFormat* format, const DirectoryEntry* entry,
                          const char* image_path, const char* data_path, const char* iso_path);
void export_file_by_sector(const ImageFormat* format, const DirectoryIndex* directory,
                           const char* image_path, uint32_t lba, const char* output_path);
int copy_sectors(const ImageFormat* source_format, const char* source_path,
                 const char* target_path, uint32_t start_lba, uint32_t end_lba);

#endif
