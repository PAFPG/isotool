#ifndef IMAGE_IO_H
#define IMAGE_IO_H

#include "image_format.h"

#define SECTOR_SIZE ISO_SECTOR_SIZE
#define PVD_START_SECTOR 16
#define PVD_IDENTIFIER "CD001"

int lba_to_file_offset(const ImageFormat* format, FILE* file, uint32_t lba, uint64_t* offset);
void read_sector(const ImageFormat* format, FILE* file, uint32_t lba, uint8_t* data);
void write_sector(const ImageFormat* format, FILE* file, uint32_t lba, const uint8_t* data);

#endif
