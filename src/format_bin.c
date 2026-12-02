#include "platform.h"
#include "directory.h"
#include "volume.h"
#include "image_io.h"
#include "scan_helpers.h"
#include "progress.h"

#include <stdlib.h>

#include <inttypes.h>
#include <string.h>

enum {
    ADDRESS = 12, MODE = 15, PAYLOAD = 16, EDC = PAYLOAD + ISO_SECTOR_SIZE,
    RESERVED = EDC + 4, ECC_P = RESERVED + 8, ECC_Q = ECC_P + 172,
    XA_PAYLOAD = PAYLOAD + 8, XA_FORM1_EDC = ECC_P - 4,
    XA_FORM2_EDC = BIN_SECTOR_SIZE - 4, XA_FORM2_FLAG = 0x20
};

static const uint8_t sync_pattern[ADDRESS] = {
    0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0
};

typedef struct {
    uint32_t edc[256];
    uint8_t mul2[256], div3[256];
} CodeTables;

static void init_tables(CodeTables* t) {
    for (unsigned i = 0; i < 256; ++i) {
        uint32_t crc = i;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xd8018001) : 0);
        t->edc[i] = crc;
        t->mul2[i] = (uint8_t)((i << 1) ^ ((i & 0x80) ? 0x11d : 0));
        t->div3[i ^ t->mul2[i]] = (uint8_t)i;
    }
}

static void compute_edc(const uint8_t* data, unsigned length, const CodeTables* t, uint8_t out[4]) {
    uint32_t crc = 0;
    for (unsigned i = 0; i < length; ++i)
        crc = (crc >> 8) ^ t->edc[(uint8_t)(crc ^ data[i])];
    for (unsigned i = 0; i < 4; ++i) out[i] = (uint8_t)(crc >> (8 * i));
}

// Each interleaved Reed-Solomon codeword contributes two parity symbols.
// P covers the address through the reserved bytes; Q also covers P.
static void compute_ecc(const uint8_t* src, const CodeTables* t, unsigned words,
                        unsigned symbols, unsigned stride, unsigned step, uint8_t* out) {
    unsigned size = words * symbols;
    for (unsigned word = 0; word < words; ++word) {
        unsigned index = (word / 2) * stride + (word & 1);
        uint8_t a = 0, b = 0;
        for (unsigned i = 0; i < symbols; ++i) {
            uint8_t value = src[index];
            b ^= value;
            a = t->mul2[a ^ value];
            index += step;
            if (index >= size) index -= size;
        }
        a = t->div3[t->mul2[a] ^ b];
        out[word] = a;
        out[word + words] = a ^ b;
    }
}

static void compute_p(const uint8_t* sector, const CodeTables* t, uint8_t* out) {
    compute_ecc(sector + ADDRESS, t, 86, 24, 2, 86, out);
}

static void compute_q(const uint8_t* sector, const CodeTables* t, uint8_t* out) {
    compute_ecc(sector + ADDRESS, t, 52, 43, 86, 88, out);
}

static int all_zero(const uint8_t* data, size_t size) {
    for (size_t i = 0; i < size; ++i) if (data[i]) return 0;
    return 1;
}

static int valid_msf(const uint8_t* address) {
    for (unsigned i = 0; i < 3; ++i)
        if ((address[i] & 15) > 9 || (address[i] >> 4) > 9) return 0;
    return address[1] < 0x60 && address[2] < 0x75;
}

static uint8_t bcd(unsigned value) {
    return (uint8_t)(((value / 10) << 4) | (value % 10));
}

static int seek_sector(FILE* file, uint32_t lba, unsigned offset) {
    int64_t position = (int64_t)lba * BIN_SECTOR_SIZE + offset;
    return platform_seek(file, position, SEEK_SET) == 0;
}

typedef enum { BIN_UNKNOWN, BIN_BLANK, BIN_MODE1, BIN_XA1, BIN_XA2 } BinSectorMode;

static BinSectorMode bin_sector_mode(const uint8_t* raw, size_t raw_size) {
    if (raw_size < PAYLOAD) return BIN_UNKNOWN;
    if (raw[MODE] == 1) return BIN_MODE1;
    if (raw[MODE] == 2 && raw_size >= XA_PAYLOAD && !memcmp(raw + PAYLOAD, raw + PAYLOAD + 4, 4))
        return raw[PAYLOAD + 2] & XA_FORM2_FLAG ? BIN_XA2 : BIN_XA1;
    return all_zero(raw, raw_size) ? BIN_BLANK : BIN_UNKNOWN;
}

const uint8_t* bin_sector_payload(const uint8_t* raw, size_t raw_size, size_t* payload_size) {
    BinSectorMode mode = bin_sector_mode(raw, raw_size);
    size_t offset = mode == BIN_XA1 || mode == BIN_XA2 ? XA_PAYLOAD : PAYLOAD;
    *payload_size = mode == BIN_XA2 ? BIN_XA_FORM2_SIZE : ISO_SECTOR_SIZE;
    if (mode == BIN_UNKNOWN || raw_size < offset + *payload_size) {
        *payload_size = 0;
        return NULL;
    }
    return raw + offset;
}

static size_t read_bin_payload(FILE* file, uint32_t lba, uint8_t* data, size_t capacity) {
    uint8_t raw[BIN_SECTOR_SIZE];
    if (!seek_sector(file, lba, 0)) return 0;
    size_t bytes = fread(raw, 1, sizeof raw, file), size;
    const uint8_t* payload = bin_sector_payload(raw, bytes, &size);
    if (!payload || size > capacity || ferror(file)) return 0;
    memcpy(data, payload, size);
    return size;
}

size_t bin_read_payload(FILE* file, uint32_t lba, uint8_t* data) {
    return read_bin_payload(file, lba, data, BIN_XA_FORM2_SIZE);
}

static int bin_read(FILE* file, uint32_t lba, uint8_t* data) {
    return read_bin_payload(file, lba, data, ISO_SECTOR_SIZE) == ISO_SECTOR_SIZE;
}

static int bin_write(FILE* file, uint32_t lba, const uint8_t* data) {
    uint8_t sector[BIN_SECTOR_SIZE];
    CodeTables t;
    if (!seek_sector(file, lba, 0) || fread(sector, 1, sizeof sector, file) != sizeof sector)
        return 0;
    BinSectorMode mode = bin_sector_mode(sector, sizeof sector);
    if (mode == BIN_BLANK) {
        uint8_t pvd[BIN_SECTOR_SIZE];
        if (seek_sector(file, PVD_START_SECTOR, 0) && fread(pvd, 1, sizeof pvd, file) == sizeof pvd &&
            pvd[MODE] == 2) {
            fprintf(stderr, "Cannot reconstruct the XA subheader of blank sector %u\n", lba);
            return 0;
        }
        uint64_t frame = (uint64_t)lba + 150;
        if (frame >= 100 * 60 * 75) return 0; // Two BCD digits for minutes.
        memcpy(sector, sync_pattern, sizeof sync_pattern);
        sector[ADDRESS] = bcd((unsigned)(frame / (60 * 75)));
        sector[ADDRESS + 1] = bcd((unsigned)(frame / 75 % 60));
        sector[ADDRESS + 2] = bcd((unsigned)(frame % 75));
        sector[MODE] = 1;
        mode = BIN_MODE1;
    } else if (memcmp(sector, sync_pattern, sizeof sync_pattern) ||
               (mode != BIN_MODE1 && mode != BIN_XA1) || !valid_msf(sector + ADDRESS)) {
        return 0;
    }
    init_tables(&t);
    uint8_t header[PAYLOAD - ADDRESS];
    if (mode == BIN_XA1) {
        memcpy(sector + XA_PAYLOAD, data, ISO_SECTOR_SIZE);
        compute_edc(sector + PAYLOAD, XA_FORM1_EDC - PAYLOAD, &t, sector + XA_FORM1_EDC);
        memcpy(header, sector + ADDRESS, sizeof header);
        memset(sector + ADDRESS, 0, sizeof header);
    } else {
        memcpy(sector + PAYLOAD, data, ISO_SECTOR_SIZE);
        compute_edc(sector, EDC, &t, sector + EDC);
        memset(sector + RESERVED, 0, ECC_P - RESERVED);
    }
    compute_p(sector, &t, sector + ECC_P);
    compute_q(sector, &t, sector + ECC_Q);
    if (mode == BIN_XA1) memcpy(sector + ADDRESS, header, sizeof header);
    return seek_sector(file, lba, 0) && fwrite(sector, 1, sizeof sector, file) == sizeof sector;
}

typedef enum {
    CHECK_SKIPPED, CHECK_OK, CHECK_BAD, CHECK_NOT_APPLICABLE, CHECK_MISSING
} CheckStatus;

typedef struct {
    const char* reasons[3];
    unsigned count;
    int blank;
    CheckStatus edc, ecc_p, ecc_q;
} SectorCheck;

static CheckStatus compare_code(const uint8_t* stored, const uint8_t* expected, size_t size) {
    return memcmp(stored, expected, size) ? CHECK_BAD : CHECK_OK;
}

static const char* check_status_text(CheckStatus status) {
    static const char* const text[] = {
        [CHECK_SKIPPED] = "skipped", [CHECK_OK] = "ok", [CHECK_BAD] = "bad",
        [CHECK_NOT_APPLICABLE] = "n/a", [CHECK_MISSING] = "missing"
    };
    return text[status];
}

static void print_code_status(CheckStatus status, int color) {
    const char* style = status == CHECK_OK ? ISO_TOOL_ANSI_GREEN :
                        status == CHECK_BAD ? ISO_TOOL_ANSI_RED : "";
    printf("%s%s%s", platform_color(color, style), check_status_text(status),
           platform_color(color && *style, ISO_TOOL_ANSI_RESET));
}

static void print_check_status(const SectorCheck* check, int color) {
    fputs("EDC=", stdout);
    print_code_status(check->edc, color);
    fputs(", ECCP=", stdout);
    print_code_status(check->ecc_p, color);
    fputs(", ECCQ=", stdout);
    print_code_status(check->ecc_q, color);
}

static int q_only_mismatch(const SectorCheck* check) {
    return !check->count && check->edc == CHECK_OK &&
           check->ecc_p == CHECK_OK && check->ecc_q == CHECK_BAD;
}

static SectorCheck check_sector(uint8_t* sector, const CodeTables* t) {
    uint8_t expected[ECC_Q - ECC_P];
    SectorCheck check = {0};
    if (all_zero(sector, BIN_SECTOR_SIZE)) {
        check.blank = 1;
        return check;
    }
    if (memcmp(sector, sync_pattern, sizeof sync_pattern))
        check.reasons[check.count++] = "invalid sync";
    if (!valid_msf(sector + ADDRESS)) check.reasons[check.count++] = "invalid MSF address";

    if (sector[MODE] == 1) {
        compute_edc(sector, EDC, t, expected);
        check.edc = compare_code(sector + EDC, expected, 4);
        if (!all_zero(sector + RESERVED, ECC_P - RESERVED))
            check.reasons[check.count++] = "nonzero reserved bytes";
    } else if (sector[MODE] == 2) {
        if (memcmp(sector + PAYLOAD, sector + PAYLOAD + 4, 4)) {
            check.reasons[check.count++] = "XA subheader mismatch";
            return check;
        }
        if (sector[PAYLOAD + 2] & XA_FORM2_FLAG) {
            check.ecc_p = check.ecc_q = CHECK_NOT_APPLICABLE;
            if (all_zero(sector + XA_FORM2_EDC, 4)) check.edc = CHECK_MISSING;
            else {
                compute_edc(sector + PAYLOAD, XA_FORM2_EDC - PAYLOAD, t, expected);
                check.edc = compare_code(sector + XA_FORM2_EDC, expected, 4);
            }
            return check;
        }
        compute_edc(sector + PAYLOAD, XA_FORM1_EDC - PAYLOAD, t, expected);
        check.edc = compare_code(sector + XA_FORM1_EDC, expected, 4);
        // Mode 2 Form 1 treats the address and mode as zero for both parity fields.
        memset(sector + ADDRESS, 0, PAYLOAD - ADDRESS);
    } else {
        check.reasons[check.count++] = "unsupported mode";
        return check;
    }

    compute_p(sector, t, expected);
    check.ecc_p = compare_code(sector + ECC_P, expected, ECC_Q - ECC_P);
    compute_q(sector, t, expected);
    check.ecc_q = compare_code(sector + ECC_Q, expected, BIN_SECTOR_SIZE - ECC_Q);
    return check;
}

static void print_sector_location(uint64_t lba, const DirectoryIndex* directory, int indexed,
                                  ScanPaths* affected, ScanPathSeverity severity, int color) {
    const DirectoryEntry* entry = lba <= UINT32_MAX ? find_file_by_sector(directory, (uint32_t)lba) : NULL;
    if (entry) {
        printf(" | File/Dir: %s%s%s", platform_color(color, ISO_TOOL_ANSI_CYAN),
               entry->path, platform_color(color, ISO_TOOL_ANSI_RESET));
        if (!entry->is_directory) remember_path_severity(affected, entry->path, severity);
    } else {
        fputs(indexed ? " | No file found" : " | File/Dir unknown: ISO 9660 directory unavailable", stdout);
    }
}

enum { BIN_BATCH_SECTORS = 128 };

static int bin_verify(const char* path) {
    FILE* file = fopen(path, "rb");
    DirectoryIndex directory = {0};
    uint64_t lba = 0, bad = 0, no_edc = 0;
    int success = 1;
    if (!file) {
        perror(path);
        return 0;
    }
    const ImageFormat directory_format = bin_format;
    int64_t size = platform_file_size(file);
    if (size < 0) perror(path);
    int structure_ok = size >= 0 && verify_iso_structure(&directory_format, file,
                                                        (uint64_t)size / BIN_SECTOR_SIZE);
    int indexed = load_directory_from_file(&directory, &directory_format, file);
    if (platform_seek(file, 0, SEEK_SET) != 0) {
        perror(path);
        free_directory_entries(&directory);
        fclose(file);
        return 0;
    }
    clearerr(file);
    uint64_t total = size > 0 ? ((uint64_t)size + BIN_SECTOR_SIZE - 1) / BIN_SECTOR_SIZE : 0;
    uint8_t* batch = malloc(BIN_BATCH_SECTORS * BIN_SECTOR_SIZE);
    if (!batch) {
        perror("Failed to allocate BIN batch");
        free_directory_entries(&directory);
        fclose(file);
        return 0;
    }
    int color = platform_stdout_color();
    const char* warning = platform_color(color, ISO_TOOL_ANSI_YELLOW);
    const char* failed = platform_color(color, ISO_TOOL_ANSI_RED);
    const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);
    ScanPaths affected = {0};
    Progress progress = progress_start("Checking integrity", total);
    CodeTables t;
    init_tables(&t);
    for (;;) {
        size_t bytes = fread(batch, 1, BIN_BATCH_SECTORS * BIN_SECTOR_SIZE, file);
        size_t sectors = bytes / BIN_SECTOR_SIZE;
        for (size_t i = 0; i < sectors; ++i, ++lba) {
            SectorCheck check = check_sector(batch + i * BIN_SECTOR_SIZE, &t);
            no_edc += check.edc == CHECK_MISSING;
            if (check.blank || check.count || check.edc == CHECK_BAD ||
                check.ecc_p == CHECK_BAD || check.ecc_q == CHECK_BAD) {
                progress_clear(&progress);
                ScanPathSeverity severity = q_only_mismatch(&check) ? SCAN_PATH_WARN : SCAN_PATH_BAD;
                if (check.blank) {
                    printf("LBA %" PRIu64 ": %sBAD%s | %sBlank sector%s", lba, failed, reset, failed, reset);
                } else if (severity == SCAN_PATH_WARN) {
                    printf("LBA %" PRIu64 ": %sWARN | ", lba, warning);
                    print_check_status(&check, 0);
                    printf("%s (Q parity mismatch alone does not prove file data corruption)", reset);
                } else {
                    printf("LBA %" PRIu64 ": %sBAD%s | ", lba, failed, reset);
                    for (unsigned j = 0; j < check.count; ++j)
                        printf("%s%s", check.reasons[j], j + 1 == check.count ? " | " : ", ");
                    print_check_status(&check, color);
                }
                print_sector_location(lba, &directory, indexed, &affected, severity, color);
                putchar('\n');
                ++bad;
            }
        }
        if (bytes < BIN_BATCH_SECTORS * BIN_SECTOR_SIZE) {
            if (ferror(file)) {
                progress_clear(&progress);
                fprintf(stderr, "LBA %" PRIu64 ": Read error\n", lba);
                success = 0;
            } else if (bytes % BIN_SECTOR_SIZE) {
                progress_clear(&progress);
                printf("LBA %" PRIu64 ": %sBAD%s | Truncated sector (%u of %u bytes) | ",
                       lba, failed, reset, (unsigned)(bytes % BIN_SECTOR_SIZE),
                       (unsigned)BIN_SECTOR_SIZE);
                print_check_status(&(SectorCheck){0}, color);
                print_sector_location(lba, &directory, indexed, &affected, SCAN_PATH_BAD, color);
                putchar('\n');
                ++bad;
                success = 0;
            }
            break;
        }
        progress_update(&progress, lba);
    }
    free(batch);
    if (fclose(file) != 0) {
        perror(path);
        success = 0;
    }
    if (success) progress_finish(&progress);
    else progress_clear(&progress);
    print_iso_structure_result(structure_ok);
    if (no_edc) printf("Mode 2 Form 2 sectors without EDC: %s%" PRIu64 "%s\n", warning, no_edc, reset);
    printf("Sectors with integrity issues: %s%" PRIu64 "%s\n",
           bad ? warning : platform_color(color, ISO_TOOL_ANSI_GREEN), bad, reset);
    print_scan_paths(&affected, "Summary of Files with Sector Integrity Issues:");
    free(affected.items);
    free_directory_entries(&directory);
    return success && structure_ok;
}

int bin_print_sector_modes(const char* path) {
    FILE* file = fopen(path, "rb");
    if (!file) { perror(path); return 0; }
    uint8_t raw[BIN_BATCH_SECTORS * BIN_SECTOR_SIZE];
    uint64_t counts[BIN_XA2 + 1] = {0};
    size_t bytes;
    int partial = 0;
    while ((bytes = fread(raw, 1, sizeof raw, file)) != 0) {
        for (size_t i = 0; i + BIN_SECTOR_SIZE <= bytes; i += BIN_SECTOR_SIZE)
            ++counts[bin_sector_mode(raw + i, BIN_SECTOR_SIZE)];
        partial = (bytes % BIN_SECTOR_SIZE) != 0;
    }
    int ok = !ferror(file);
    fclose(file);
    if (!ok) { fprintf(stderr, "Failed to scan BIN sector modes\n"); return 0; }
    const char* names[] = {"Unknown", "Blank", "Mode 1", "Mode 2 XA Form 1", "Mode 2 XA Form 2"};
    puts("BIN sector modes:");
    for (size_t i = 0; i <= BIN_XA2; ++i)
        if (counts[i]) printf("  %s: %" PRIu64 " sectors\n", names[i], counts[i]);
    if (partial) puts("  Partial final sector");
    return 1;
}

static uint64_t bin_conversion_limit(FILE* input, uint64_t total, uint8_t* raw) {
    uint8_t pvd[ISO_SECTOR_SIZE];
    if (!bin_read(input, PVD_START_SECTOR, pvd) || pvd[0] != 1 ||
        memcmp(pvd + 1, PVD_IDENTIFIER, 5) || pvd[128] != 0 || pvd[129] != 8)
        return total;
    uint32_t volume = (uint32_t)pvd[80] | (uint32_t)pvd[81] << 8 |
                      (uint32_t)pvd[82] << 16 | (uint32_t)pvd[83] << 24;
    if (volume <= PVD_START_SECTOR || volume >= total || !seek_sector(input, volume, 0))
        return total;
    size_t bytes;
    while ((bytes = fread(raw, 1, BIN_BATCH_SECTORS * BIN_SECTOR_SIZE, input)) != 0)
        for (size_t i = 0; i + BIN_SECTOR_SIZE <= bytes; i += BIN_SECTOR_SIZE)
            if (bin_sector_mode(raw + i, BIN_SECTOR_SIZE) == BIN_XA2) return volume;
    return total;
}

int bin_to_iso(const char* input_path, const char* output_path) {
    FILE* input = fopen(input_path, "rb");
    if (!input) {
        perror("Failed to open BIN");
        return 0;
    }
    FILE* output = platform_create_new(output_path);
    if (!output) {
        perror("Failed to create new ISO");
        fclose(input);
        return 0;
    }

    uint8_t* raw = malloc(BIN_BATCH_SECTORS * BIN_SECTOR_SIZE);
    uint64_t count = 0;
    int64_t size = platform_file_size(input);
    uint64_t total = size > 0 ? (uint64_t)size / BIN_SECTOR_SIZE : 0;
    uint64_t limit = raw ? bin_conversion_limit(input, total, raw) : total;
    int volume_only = limit < total;
    if (volume_only) printf("Converting only the declared ISO volume; omitting BIN padding\n");
    Progress progress = progress_start("Converting BIN", limit);
    int ok = raw != NULL && platform_seek(input, 0, SEEK_SET) == 0;
    if (!ok) perror("Failed to prepare BIN conversion");
    while (ok) {
        size_t requested = BIN_BATCH_SECTORS * BIN_SECTOR_SIZE;
        if (volume_only && limit - count < BIN_BATCH_SECTORS)
            requested = (size_t)(limit - count) * BIN_SECTOR_SIZE;
        if (!requested) break;
        size_t bytes = fread(raw, 1, requested, input);
        size_t sectors = bytes / BIN_SECTOR_SIZE;
        if (ferror(input) || bytes % BIN_SECTOR_SIZE || (volume_only && bytes != requested)) {
            progress_clear(&progress);
            fprintf(stderr, "Cannot read complete BIN sector at LBA %" PRIu64 "\n", count + sectors);
            ok = 0;
            break;
        }
        // Compact in place: each destination ends before the next raw sector.
        for (size_t i = 0; i < sectors; ++i) {
            size_t payload_size;
            const uint8_t* payload = bin_sector_payload(raw + i * BIN_SECTOR_SIZE, BIN_SECTOR_SIZE, &payload_size);
            if (!payload || payload_size != ISO_SECTOR_SIZE) {
                progress_clear(&progress);
                fprintf(stderr, "Cannot convert BIN sector at LBA %" PRIu64 " to a 2048-byte ISO block\n", count + i);
                ok = 0;
                break;
            }
            memmove(raw + i * ISO_SECTOR_SIZE, payload, ISO_SECTOR_SIZE);
        }
        if (!ok) break;
        if (fwrite(raw, ISO_SECTOR_SIZE, sectors, output) != sectors) {
            progress_clear(&progress);
            perror("Failed to write ISO");
            ok = 0;
            break;
        }
        count += sectors;
        if (bytes < BIN_BATCH_SECTORS * BIN_SECTOR_SIZE) break;
        progress_update(&progress, count);
    }
    free(raw);
    fclose(input);
    if (fclose(output) != 0) {
        progress_clear(&progress);
        perror("Failed to finish ISO");
        ok = 0;
    }
    if (!ok) remove(output_path);
    else {
        progress_finish(&progress);
        int color = platform_stdout_color();
        printf("%sConverted%s %" PRIu64 " sectors to %s%s%s\n",
               platform_color(color, ISO_TOOL_ANSI_GREEN), platform_color(color, ISO_TOOL_ANSI_RESET),
               count, platform_color(color, ISO_TOOL_ANSI_CYAN), output_path,
               platform_color(color, ISO_TOOL_ANSI_RESET));
    }
    return ok;
}

const ImageFormat bin_format = {
    "bin", "BIN/CUE", BIN_SECTOR_SIZE, bin_read, bin_write, bin_verify
};
