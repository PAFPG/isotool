#include "commands.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#include "image_io.h"
#include "platform.h"
#include "progress.h"

#define COMPARE_BATCH 128

typedef struct {
    const char* path;
    const ImageFormat* format;
    FILE* file;
    DirectoryIndex directory;
    uint8_t* batch;
    uint64_t bytes, sectors;
    uint32_t volume;
} CompareImage;

typedef enum { MISSING, VOLUME, PADDING, PARTIAL_PADDING } SectorRegion;

static int open_image(CompareImage* image) {
    image->file = fopen(image->path, "rb");
    if (!image->file) {
        perror(image->path);
        return 0;
    }
    int64_t bytes = platform_file_size(image->file);
    if (bytes < 0) {
        perror(image->path);
        return 0;
    }
    image->bytes = (uint64_t)bytes;
    uint32_t stride = image->format->sector_size;
    image->sectors = image->bytes / stride + (image->bytes % stride != 0);
    uint8_t pvd[SECTOR_SIZE];
    if (image->bytes / stride <= PVD_START_SECTOR ||
        !image->format->read_sector(image->file, PVD_START_SECTOR, pvd) ||
        memcmp(pvd, "\x01" PVD_IDENTIFIER "\x01", 7) ||
        memcmp(pvd + 128, "\x00\x08\x08\x00", 4)) {
        fprintf(stderr, "%s: no valid ISO 9660 primary volume descriptor with 2048-byte blocks at LBA 16\n",
                image->path);
        return 0;
    }
    uint32_t le = 0, be = 0;
    for (unsigned i = 0; i < 4; ++i) {
        le |= (uint32_t)pvd[80 + i] << (8 * i);
        be = (be << 8) | pvd[84 + i];
    }
    if (le != be || le <= PVD_START_SECTOR || le > image->bytes / stride) {
        fprintf(stderr, "%s: invalid or truncated ISO 9660 volume\n", image->path);
        return 0;
    }
    image->volume = le;
    if (!load_directory_from_file(&image->directory, image->format, image->file))
        fprintf(stderr, "%s: cannot read ISO 9660 directory; file paths unavailable\n", image->path);
    image->batch = malloc((size_t)COMPARE_BATCH * stride);
    if (!image->batch || platform_seek(image->file, 0, SEEK_SET) != 0) {
        perror(image->path);
        return 0;
    }
    return 1;
}

static int read_batch(CompareImage* image, uint64_t lba, size_t count) {
    if (lba >= image->sectors) return 1;
    size_t stride = image->format->sector_size;
    uint64_t remaining = image->bytes - lba * stride;
    size_t bytes = count * stride;
    if (remaining < bytes) bytes = (size_t)remaining;
    size_t read = fread(image->batch, 1, bytes, image->file);
    if (read == bytes && !ferror(image->file)) return 1;
    fprintf(stderr, "%s: cannot read sector at LBA %" PRIu64 "\n", image->path, lba + read / stride);
    return 0;
}

static SectorRegion sector_region(const CompareImage* image, uint64_t lba) {
    if (lba < image->volume) return VOLUME;
    if (lba >= image->sectors) return MISSING;
    if (lba == image->bytes / image->format->sector_size) return PARTIAL_PADDING;
    return PADDING;
}

static const uint8_t* sector_data(const CompareImage* image, SectorRegion region,
                                  size_t index, size_t* length) {
    size_t stride = image->format->sector_size;
    *length = 0;
    if (region == MISSING) return NULL;
    const uint8_t* sector = image->batch + index * stride;
    if (region == PARTIAL_PADDING) {
        *length = (size_t)(image->bytes % stride);
        return sector;
    }
    *length = SECTOR_SIZE;
    return image->format == &bin_format ? bin_sector_payload(sector, stride, length) : sector;
}

static void print_side(char side, const CompareImage* image, SectorRegion region,
                       uint64_t first, uint64_t last) {
    static const char* const names[] = {"missing", "volume", "padding", "partial padding"};
    printf(" | %c: %s", side, names[region]);
    if (region == PARTIAL_PADDING)
        printf(" (%" PRIu64 " bytes)", image->bytes % image->format->sector_size);
    if (region != VOLUME) return;
    for (size_t i = 0; i < image->directory.count; ++i) {
        const DirectoryEntry* entry = &image->directory.entries[i];
        if (entry->size && entry->start_lba <= last && entry->end_lba >= first)
            printf(" %s", entry->path);
    }
}

static void print_range(const CompareImage* a, const CompareImage* b, SectorRegion ra,
                        SectorRegion rb, uint64_t first, uint64_t last, Progress* progress) {
    progress_clear(progress);
    printf("LBA %" PRIu64, first);
    if (last != first) printf("-%" PRIu64, last);
    print_side('A', a, ra, first, last);
    print_side('B', b, rb, first, last);
    putchar('\n');
}

static int compare_images(CompareImage* a, CompareImage* b) {
    printf("A: %s (%" PRIu32 " volume sectors)\nB: %s (%" PRIu32 " volume sectors)\n",
           a->path, a->volume, b->path, b->volume);
    uint64_t total = a->sectors > b->sectors ? a->sectors : b->sectors;
    uint64_t volume_diff = 0, padding_diff = 0, first = 0;
    SectorRegion previous_a = MISSING, previous_b = MISSING;
    int pending = 0;
    Progress progress = progress_start("Comparing images", total);
    for (uint64_t base = 0; base < total;) {
        size_t count = total - base > COMPARE_BATCH ? COMPARE_BATCH : (size_t)(total - base);
        if (!read_batch(a, base, count) || !read_batch(b, base, count)) {
            progress_clear(&progress);
            return 2;
        }
        for (size_t i = 0; i < count; ++i) {
            uint64_t lba = base + i;
            SectorRegion ra = sector_region(a, lba), rb = sector_region(b, lba);
            size_t na, nb;
            const uint8_t* pa = sector_data(a, ra, i, &na);
            const uint8_t* pb = sector_data(b, rb, i, &nb);
            if ((!pa && ra != MISSING) || (!pb && rb != MISSING)) {
                progress_clear(&progress);
                fprintf(stderr, "%s: unsupported BIN sector at LBA %" PRIu64 "\n",
                        !pa && ra != MISSING ? a->path : b->path, lba);
                return 2;
            }
            int different = ra != rb || na != nb ||
                            (ra == PARTIAL_PADDING && a->format != b->format) ||
                            (na && memcmp(pa, pb, na));
            if (pending && (!different || ra != previous_a || rb != previous_b)) {
                print_range(a, b, previous_a, previous_b, first, lba - 1, &progress);
                pending = 0;
            }
            if (different) {
                if (!pending) first = lba;
                pending = 1;
                previous_a = ra;
                previous_b = rb;
                if (ra == VOLUME || rb == VOLUME) ++volume_diff;
                else ++padding_diff;
            }
        }
        base += count;
        progress_update(&progress, base);
    }
    if (pending) print_range(a, b, previous_a, previous_b, first, total - 1, &progress);
    progress_finish(&progress);
    printf("Differing volume sectors: %" PRIu64 "\nDiffering padding sectors: %" PRIu64 "\n",
           volume_diff, padding_diff);
    return volume_diff || padding_diff ? 1 : 0;
}

int validate_compare(const CommandContext* ctx) {
    if (ctx->argc == 4) return 0;
    fprintf(stderr, "Usage: %s compare <image-a> <image-b>\n", ctx->argv[0]);
    return 2;
}

int cmd_compare(const CommandContext* ctx) {
    CompareImage a = {.path = ctx->argv[2], .format = ctx->format};
    CompareImage b = {.path = ctx->argv[3], .format = detect_file_format(ctx->argv[3])};
    int status = open_image(&a) && open_image(&b) ? compare_images(&a, &b) : 2;
    free_directory_entries(&a.directory);
    free_directory_entries(&b.directory);
    free(a.batch);
    free(b.batch);
    if (a.file) fclose(a.file);
    if (b.file) fclose(b.file);
    return status;
}
