#include "platform.h"
#include "image_io.h"
#include "volume.h"

#include <inttypes.h>
#include <string.h>

static int iso_read(FILE* file, uint32_t lba, uint8_t* data) {
    return platform_seek(file, (int64_t)lba * ISO_SECTOR_SIZE, SEEK_SET) == 0 &&
           fread(data, 1, ISO_SECTOR_SIZE, file) == ISO_SECTOR_SIZE;
}

static int iso_write(FILE* file, uint32_t lba, const uint8_t* data) {
    return platform_seek(file, (int64_t)lba * ISO_SECTOR_SIZE, SEEK_SET) == 0 &&
           fwrite(data, 1, ISO_SECTOR_SIZE, file) == ISO_SECTOR_SIZE;
}

typedef struct {
    uint32_t lba, size;
} IsoExtent;

typedef struct IsoDirectory {
    IsoExtent extent;
    const struct IsoDirectory* parent;
} IsoDirectory;

static int read_both_endian(const uint8_t* bytes, unsigned width, uint32_t* value) {
    uint32_t little = 0, big = 0;
    for (unsigned i = 0; i < width; ++i) {
        little |= (uint32_t)bytes[i] << (8 * i);
        big = (big << 8) | bytes[width + i];
    }
    *value = little;
    return little == big;
}

static int iso_issue(uint32_t lba, unsigned offset, const char* message) {
    int color = platform_stdout_color();
    printf("%sLBA %" PRIu32 ", offset %u%s: %s\n", platform_color(color, ISO_TOOL_ANSI_RED),
           lba, offset, platform_color(color, ISO_TOOL_ANSI_RESET), message);
    return 0;
}

static int read_extent(const uint8_t* record, uint32_t blocks, uint32_t lba,
                       unsigned offset, IsoExtent* extent) {
    uint32_t start, size, sequence;
    if (!read_both_endian(record + 2, 4, &start) ||
        !read_both_endian(record + 10, 4, &size) ||
        !read_both_endian(record + 28, 2, &sequence))
        return iso_issue(lba, offset, "directory record has inconsistent endian copies");
    if (sequence != 1)
        return iso_issue(lba, offset, "directory record refers to an unsupported volume sequence");

    uint64_t data_lba = (uint64_t)start + record[1];
    uint64_t data_blocks = ((uint64_t)size + ISO_SECTOR_SIZE - 1) / ISO_SECTOR_SIZE;
    unsigned unit = record[26], gap = record[27];
    if ((gap && !unit) || ((record[25] & 2) && (unit || gap)))
        return iso_issue(lba, offset, "invalid directory record interleave fields");
    if (data_blocks && unit) data_blocks += ((data_blocks - 1) / unit) * gap;
    if (data_lba + data_blocks > blocks)
        return iso_issue(lba, offset, "directory record extent is outside the declared volume");
    *extent = (IsoExtent){(uint32_t)data_lba, size};
    return 1;
}

static int verify_directory(const ImageFormat* format, FILE* file, const IsoDirectory* dir,
                            uint32_t blocks) {
    uint8_t buffer[ISO_SECTOR_SIZE];
    uint32_t lba = dir->extent.lba, remaining = dir->extent.size;
    unsigned depth = 1, special = 0;
    for (const IsoDirectory* parent = dir->parent; parent; parent = parent->parent) {
        if (parent->extent.lba == lba) return iso_issue(lba, 0, "directory cycle");
        if (++depth > 64) return iso_issue(lba, 0, "directory nesting exceeds verification limit");
    }
    if (!remaining) return iso_issue(lba, 0, "empty directory extent");

    while (remaining) {
        if (!format->read_sector(file, lba, buffer)) return iso_issue(lba, 0, "cannot read directory block");
        unsigned limit = remaining < ISO_SECTOR_SIZE ? remaining : ISO_SECTOR_SIZE;
        for (unsigned offset = 0; offset < limit;) {
            const uint8_t* record = buffer + offset;
            unsigned length = record[0];
            if (!length) {
                for (unsigned i = offset + 1; i < limit; ++i)
                    if (buffer[i]) return iso_issue(lba, i, "nonzero directory padding");
                break;
            }
            if (length < 34 || length > limit - offset || (length & 1))
                return iso_issue(lba, offset, "invalid directory record length");
            unsigned name_length = record[32];
            if (!name_length || 33 + name_length + !(name_length & 1) > length)
                return iso_issue(lba, offset, "invalid directory record identifier length");

            IsoExtent extent;
            if (!read_extent(record, blocks, lba, offset, &extent)) return 0;
            int is_directory = (record[25] & 2) != 0;
            int is_special = name_length == 1 && record[33] <= 1;
            if (special < 2) {
                const IsoDirectory* target = special == 1 && dir->parent ? dir->parent : dir;
                if (!is_special || record[33] != special || !is_directory ||
                    extent.lba != target->extent.lba || extent.size != target->extent.size)
                    return iso_issue(lba, offset, "inconsistent self or parent directory record");
                ++special;
            } else if (is_special) {
                return iso_issue(lba, offset, "unexpected self or parent directory record");
            } else if (is_directory) {
                IsoDirectory child = {extent, dir};
                if (!verify_directory(format, file, &child, blocks)) return 0;
            }
            offset += length;
        }
        if (special < 2) return iso_issue(lba, 0, "missing self or parent directory record");
        remaining -= limit;
        ++lba;
    }
    return 1;
}

int verify_iso_structure(const ImageFormat* format, FILE* file, uint64_t image_sectors) {
    uint8_t descriptor[ISO_SECTOR_SIZE];
    uint64_t limit = image_sectors;
    uint32_t blocks = 0;
    IsoDirectory root = {0};
    for (uint32_t lba = PVD_START_SECTOR; lba < limit && lba < UINT32_MAX; ++lba) {
        if (!format->read_sector(file, lba, descriptor)) return iso_issue(lba, 0, "cannot read volume descriptor");
        if ((descriptor[0] > 3 && descriptor[0] != 255) ||
            memcmp(descriptor + 1, PVD_IDENTIFIER, 5) ||
            (descriptor[6] != 1 && !(descriptor[0] == 2 && descriptor[6] == 2)))
            return iso_issue(lba, 0, "invalid ISO 9660 volume descriptor");
        if (descriptor[0] == 255) {
            if (!blocks) return iso_issue(lba, 0, "missing primary volume descriptor");
            return verify_directory(format, file, &root, blocks);
        }
        if (descriptor[0] != 1 || blocks) continue;
        uint32_t block_size, set_size, sequence;
        if (!read_both_endian(descriptor + 80, 4, &blocks) ||
            !read_both_endian(descriptor + 128, 2, &block_size))
            return iso_issue(lba, 80, "inconsistent volume size or logical block size");
        if (block_size != ISO_SECTOR_SIZE)
            return iso_issue(lba, 128, "unsupported ISO logical block size (expected 2048 bytes)");
        if (!read_both_endian(descriptor + 120, 2, &set_size) ||
            !read_both_endian(descriptor + 124, 2, &sequence) || set_size != 1 || sequence != 1)
            return iso_issue(lba, 120, "unsupported or inconsistent volume set");
        if (blocks <= lba) return iso_issue(lba, 80, "declared volume is too small");
        if (blocks > limit) return iso_issue(lba, 80, "image is shorter than the declared volume");
        limit = blocks;
        const uint8_t* record = descriptor + 156;
        // Some mastering tools write a zero identifier length in the embedded root record.
        if (record[0] != 34 || record[32] > 1 || record[33] != 0 || !(record[25] & 2))
            return iso_issue(lba, 156, "invalid root directory record");
        if (!read_extent(record, blocks, lba, 156, &root.extent)) return 0;
    }
    return iso_issue(PVD_START_SECTOR, 0, blocks ? "missing volume descriptor terminator" :
                                                   "missing primary volume descriptor");
}

void print_iso_structure_result(int ok) {
    int color = platform_stdout_color();
    printf("ISO 9660 structure: %s%s%s\n",
           platform_color(color, ok ? ISO_TOOL_ANSI_GREEN : ISO_TOOL_ANSI_RED),
           ok ? "OK" : "verification failed", platform_color(color, ISO_TOOL_ANSI_RESET));
}

static int iso_verify(const char* path) {
    FILE* file = fopen(path, "rb");
    if (!file) {
        perror(path);
        return 0;
    }
    int64_t size = platform_file_size(file);
    int ok = 0;
    if (size < 0) perror(path);
    else ok = verify_iso_structure(&iso_format, file, (uint64_t)size / ISO_SECTOR_SIZE);
    if (fclose(file) != 0) {
        perror(path);
        ok = 0;
    }
    print_iso_structure_result(ok);
    puts("Structure only: file contents and file integrity were not verified.");
    return ok;
}

const ImageFormat iso_format = {
    "iso", "ISO", ISO_SECTOR_SIZE, iso_read, iso_write, iso_verify
};
