#include "image_io.h"
#include "platform.h"

#include <stdlib.h>

int lba_to_file_offset(const ImageFormat* format, FILE* file, uint32_t lba, uint64_t* offset) {
    *offset = (uint64_t)lba * format->sector_size;
    if (format != &bin_format) return 1;
    uint8_t raw[BIN_SECTOR_SIZE];
    if (platform_seek(file, (int64_t)*offset, SEEK_SET) != 0) return 0;
    size_t bytes = fread(raw, 1, sizeof raw, file), size;
    const uint8_t* payload = bin_sector_payload(raw, bytes, &size);
    if (!payload || ferror(file)) return 0;
    *offset += (uint64_t)(payload - raw);
    return 1;
}

void read_sector(const ImageFormat* format, FILE* file, uint32_t lba, uint8_t* data) {
    if (!format->read_sector(file, lba, data)) {
        fprintf(stderr, "Failed to read %s sector %u\n", format->name, lba);
        exit(1);
    }
}

void write_sector(const ImageFormat* format, FILE* file, uint32_t lba, const uint8_t* data) {
    if (!format->write_sector(file, lba, data)) {
        fprintf(stderr, "Failed to write %s sector %u\n", format->name, lba);
        exit(1);
    }
}
