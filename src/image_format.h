#ifndef IMAGE_FORMAT_H
#define IMAGE_FORMAT_H

#include <stdint.h>
#include <stdio.h>

#define ISO_SECTOR_SIZE 2048
#define BIN_SECTOR_SIZE 2352

typedef struct ImageFormat {
    const char *extension, *name;
    uint32_t sector_size;
    int (*read_sector)(FILE*, uint32_t, uint8_t*);
    int (*write_sector)(FILE*, uint32_t, const uint8_t*);
    int (*verify)(const char*);
} ImageFormat;

extern const ImageFormat iso_format, bin_format;
const ImageFormat* detect_file_format(const char* path);
#define BIN_XA_FORM2_SIZE 2324

const uint8_t* bin_sector_payload(const uint8_t* raw, size_t raw_size, size_t* payload_size);
size_t bin_read_payload(FILE* file, uint32_t lba, uint8_t* data);
int bin_print_sector_modes(const char* path);
int bin_to_iso(const char* input_path, const char* output_path);

#endif
