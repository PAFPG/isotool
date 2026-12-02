#include "platform.h"
#include "commands.h"
#include "image_io.h"
#include "md5.h"
#include "progress.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

static void md5_to_hex_string(const uint8_t* hash, char* hex_string) {
    for (int i = 0; i < 16; i++) {
        sprintf(hex_string + (i * 2), "%02x", hash[i]);
    }
    hex_string[32] = '\0';
}

// Function to calculate MD5 hashes for ISO file
static int calculate_iso_hashes(const ImageFormat* format, const char* iso_path) {
    FILE* iso_file = fopen(iso_path, "rb");
    if (!iso_file) {
        perror("Failed to open ISO file");
        return 1;
    }

    // Get file size
    int64_t file_size = platform_file_size(iso_file);
    fseek(iso_file, 0, SEEK_SET);

    // Read PVD to get logical volume size
    uint8_t pvd[SECTOR_SIZE];
    read_sector(format, iso_file, PVD_START_SECTOR, pvd);

    if (pvd[0] != 1 || strncmp((char*)&pvd[1], "CD001", 5) != 0) {
        printf("Invalid Primary Volume Descriptor\n");
        fclose(iso_file);
        return 1;
    }

    // Get volume information
    uint32_t total_sectors_le = *((uint32_t*)(pvd + 80));
    uint16_t block_size_le = *((uint16_t*)(pvd + 128));
    uint64_t logical_volume_size = (uint64_t)total_sectors_le * block_size_le;
    uint64_t image_size =
        (uint64_t)total_sectors_le * format->sector_size;

    if (block_size_le != SECTOR_SIZE) {
        fprintf(stderr, "Unsupported logical block size: %u bytes\n",
                block_size_le);
        fclose(iso_file);
        return 1;
    }

    if (file_size < 0 || (uint64_t)file_size < image_size) {
        fprintf(stderr, "Image is truncated: expected at least %" PRIu64 " bytes\n",
                image_size);
        fclose(iso_file);
        return 1;
    }

    uint64_t padding_size = (uint64_t)file_size - image_size;

    printf("File size     : %9" PRId64 " bytes (%6.2f MB)\n", file_size,
           file_size / (1024.0 * 1024.0));
    printf("Volume size   : %9" PRIu64 " bytes (%6.2f MB)\n", logical_volume_size,
           logical_volume_size / (1024.0 * 1024.0));

    if (padding_size == 0) {
        printf("Padding size  : <no padding>\n");
    } else {
        printf("Padding size  : %9" PRIu64 " bytes (%6.2f MB)\n", padding_size,
               padding_size / (1024.0 * 1024.0));
    }

    printf("\n");

    MD5Context ctx_unpadded;
    md5Init(&ctx_unpadded);

    /* Read sequential batches instead of seeking for every 2048-byte sector.
     Raw BIN headers/trailers are excluded from the logical-volume hash. */
    const uint32_t batch_sectors = 64;
    uint8_t*       hash_buffer = malloc((size_t)batch_sectors * format->sector_size);
    if (!hash_buffer) {
        fprintf(stderr, "Failed to allocate hash buffer\n");
        fclose(iso_file);
        return 1;
    }
    if (fseek(iso_file, 0, SEEK_SET) != 0) {
        perror("Failed to seek to image start");
        free(hash_buffer);
        fclose(iso_file);
        return 1;
    }
    uint32_t remaining_sectors = total_sectors_le;
    Progress progress = progress_start("Hashing (unpadded)", total_sectors_le);
    while (remaining_sectors) {
        uint32_t count = remaining_sectors < batch_sectors
                             ? remaining_sectors
                             : batch_sectors;
        size_t   bytes = (size_t)count * format->sector_size;
        if (fread(hash_buffer, 1, bytes, iso_file) != bytes) {
            progress_clear(&progress);
            fprintf(stderr, "Failed to read image data\n");
            free(hash_buffer);
            fclose(iso_file);
            return 1;
        }
        if (format == &bin_format) {
            for (uint32_t i = 0; i < count; ++i) {
                size_t payload_size;
                const uint8_t* payload = bin_sector_payload(hash_buffer + (size_t)i * format->sector_size,
                                                            format->sector_size, &payload_size);
                if (!payload || payload_size != SECTOR_SIZE) {
                    progress_clear(&progress);
                    fprintf(stderr, "Cannot hash BIN sector %u as a 2048-byte ISO block\n",
                            total_sectors_le - remaining_sectors + i);
                    free(hash_buffer);
                    fclose(iso_file);
                    return 1;
                }
                md5Update(&ctx_unpadded, payload, SECTOR_SIZE);
            }
        } else {
            md5Update(&ctx_unpadded, hash_buffer, bytes);
        }
        remaining_sectors -= count;
        progress_update(&progress, total_sectors_le - remaining_sectors);
    }
    free(hash_buffer);

    progress_finish(&progress);
    int color = platform_stdout_color();
    const char* green = platform_color(color, ISO_TOOL_ANSI_GREEN);
    const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);

    MD5Context ctx_padded = ctx_unpadded;
    md5Finalize(&ctx_unpadded);

    uint8_t unpadded_hash[16];
    memcpy(unpadded_hash, ctx_unpadded.digest, 16);
    char unpadded_hex[33];
    md5_to_hex_string(unpadded_hash, unpadded_hex);
    printf("MD5 (unpadded): %s%s%s\n", green, unpadded_hex, reset);

    if (padding_size > 0) {
        uint8_t buffer[65536];
        if (platform_seek(iso_file, image_size, SEEK_SET) != 0) {
            perror("Failed to seek to image padding");
            fclose(iso_file);
            return 1;
        }

        uint64_t padding_read = 0;
        progress = progress_start("Hashing (padding)", padding_size);
        while (padding_read < padding_size) {
            size_t bytes_to_read = (padding_size - padding_read < sizeof(buffer))
                                       ? (size_t)(padding_size - padding_read)
                                       : sizeof(buffer);
            size_t bytes_read = fread(buffer, 1, bytes_to_read, iso_file);
            if (bytes_read == 0) {
                progress_clear(&progress);
                fprintf(stderr, "Failed to read image padding\n");
                fclose(iso_file);
                return 1;
            }

            md5Update(&ctx_padded, buffer, bytes_read);
            padding_read += bytes_read;
            progress_update(&progress, padding_read);
        }

        progress_finish(&progress);
        md5Finalize(&ctx_padded);
        uint8_t padded_hash[16];
        memcpy(padded_hash, ctx_padded.digest, 16);
        char padded_hex[33];
        md5_to_hex_string(padded_hash, padded_hex);
        printf("MD5 (padded)  : %s%s%s\n", green, padded_hex, reset);
    } else {
        printf("MD5 (padded)  : <no padding>\n");
    }

    fclose(iso_file);
    return 0;
}

int cmd_hash(const CommandContext* ctx) {
    return calculate_iso_hashes(ctx->format, ctx->argv[2]);
}
