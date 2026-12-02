#include "platform.h"
#include "volume.h"
#include "image_io.h"

#include <ctype.h>
#include <inttypes.h>
#include <string.h>
#include <time.h>

static void parse_iso_date(const char* date_str, struct tm* time) {
    // ISO 9660 Date Format: YYYYMMDDHHMMSSxx
    memset(time, 0, sizeof(struct tm));
    sscanf(date_str, "%4d%2d%2d%2d%2d%2d", &time->tm_year, &time->tm_mon,
           &time->tm_mday, &time->tm_hour, &time->tm_min, &time->tm_sec);

    // Adjust tm_year and tm_mon to match struct tm's expected values
    time->tm_year -= 1900;
    time->tm_mon -= 1;
}

static void trim_whitespace(char* str, int max_len) {
    int len = 0;
    int start = 0, end;

    // Find actual length (up to max_len or first null)
    while (len < max_len && str[len] != '\0') {
        len++;
    }

    // If no content, just null terminate and return
    if (len == 0) {
        str[0] = '\0';
        return;
    }

    end = len - 1;

    // Find first non-whitespace character
    while (start < len && isspace((unsigned char)str[start])) {
        start++;
    }

    // Find last non-whitespace character
    while (end >= start && isspace((unsigned char)str[end])) {
        end--;
    }

    // If all whitespace, just null terminate
    if (start > end) {
        str[0] = '\0';
        return;
    }

    // Move trimmed content to beginning of string
    if (start > 0) {
        memmove(str, str + start, end - start + 1);
    }

    // Null terminate
    str[end - start + 1] = '\0';
}

void display_iso_info(const ImageFormat* format, const char* iso_path) {
    FILE* iso_file = fopen(iso_path, "rb");
    if (!iso_file) {
        perror("Failed to open ISO file");
        return;
    }

    uint8_t pvd[ISO_SECTOR_SIZE];  // Always read 2048 bytes for PVD
    read_sector(format, iso_file, PVD_START_SECTOR, pvd);

    if (pvd[0] != 1 || strncmp((char*)&pvd[1], "CD001", 5) != 0) {
        printf("Invalid Primary Volume Descriptor\n");
        printf("Type: 0x%02X, Standard ID: %.5s\n", pvd[0], (char*)&pvd[1]);
        fclose(iso_file);
        return;
    }

    int color = platform_stdout_color();
    const char* blue = platform_color(color, ISO_TOOL_ANSI_BRIGHT_BLUE);
    const char* reset = platform_color(color, ISO_TOOL_ANSI_RESET);
    printf("%sPrimary Volume Descriptor Information:%s\n", blue, reset);
    printf("==========================================\n");

    // System Identifier (offset 8, length 32)
    char system_id[33] = {0};
    memcpy(system_id, pvd + 8, 32);
    trim_whitespace(system_id, 32);  // Pass field length
    printf("System ID: %s\n", strlen(system_id) > 0 ? system_id : "<empty>");

    // Volume Identifier (offset 40, length 32)
    char volume_id[33] = {0};
    memcpy(volume_id, pvd + 40, 32);
    trim_whitespace(volume_id, 32);  // Pass field length
    printf("Volume ID (Disk Name): %s\n",
           strlen(volume_id) > 0 ? volume_id : "<empty>");

    // Volume Space Size (offset 80, length 4, little-endian)
    uint32_t total_sectors_le = *((uint32_t*)(pvd + 80));
    printf("Total Sectors: %u\n", total_sectors_le);

    // Volume Set Identifier (offset 190, length 128)
    char volume_set_id[129] = {0};
    memcpy(volume_set_id, pvd + 190, 128);
    trim_whitespace(volume_set_id, 128);
    printf("Volume Set ID: %s\n",
           strlen(volume_set_id) > 0 ? volume_set_id : "<empty>");

    // Publisher Identifier (offset 318, length 128)
    char publisher[129] = {0};
    memcpy(publisher, pvd + 318, 128);
    trim_whitespace(publisher, 128);
    printf("Publisher: %s\n", strlen(publisher) > 0 ? publisher : "<empty>");

    // Data Preparer Identifier (offset 446, length 128)
    char data_preparer[129] = {0};
    memcpy(data_preparer, pvd + 446, 128);
    trim_whitespace(data_preparer, 128);
    printf("Data Preparer: %s\n",
           strlen(data_preparer) > 0 ? data_preparer : "<empty>");

    // Application Identifier (offset 574, length 128)
    char application[129] = {0};
    memcpy(application, pvd + 574, 128);
    trim_whitespace(application, 128);
    printf("Application: %s\n",
           strlen(application) > 0 ? application : "<empty>");

    // Copyright File Identifier (offset 702, length 37)
    char copyright_file[38] = {0};
    memcpy(copyright_file, pvd + 702, 37);
    trim_whitespace(copyright_file, 37);
    printf("Copyright File: %s\n",
           strlen(copyright_file) > 0 ? copyright_file : "<empty>");

    // Abstract File Identifier (offset 739, length 37)
    char abstract_file[38] = {0};
    memcpy(abstract_file, pvd + 739, 37);
    trim_whitespace(abstract_file, 37);
    printf("Abstract File: %s\n",
           strlen(abstract_file) > 0 ? abstract_file : "<empty>");

    // Bibliographic File Identifier (offset 776, length 37)
    char biblio_file[38] = {0};
    memcpy(biblio_file, pvd + 776, 37);
    trim_whitespace(biblio_file, 37);
    printf("Bibliographic File: %s\n",
           strlen(biblio_file) > 0 ? biblio_file : "<empty>");

    // Volume Creation Date and Time (offset 813, length 17)
    char creation_date[18] = {0};
    memcpy(creation_date, pvd + 813, 17);
    if (strlen(creation_date) == 17 && creation_date[0] != '0') {
        struct tm creation_time = {0};
        parse_iso_date(creation_date, &creation_time);
        char formatted_date[64];
        strftime(formatted_date, sizeof(formatted_date), "%Y-%m-%d %H:%M:%S",
                 &creation_time);
        printf("Creation Date: %s\n", formatted_date);
    } else {
        printf("Creation Date: <empty>\n");
    }

    // Volume Modification Date and Time (offset 830, length 17)
    char modification_date[18] = {0};
    memcpy(modification_date, pvd + 830, 17);
    if (strlen(modification_date) == 17 && modification_date[0] != '0') {
        struct tm mod_time = {0};
        parse_iso_date(modification_date, &mod_time);
        char formatted_date[64];
        strftime(formatted_date, sizeof(formatted_date), "%Y-%m-%d %H:%M:%S",
                 &mod_time);
        printf("Modification Date: %s\n", formatted_date);
    } else {
        printf("Modification Date: <empty>\n");
    }

    // Volume Expiration Date and Time (offset 847, length 17)
    char expiration_date[18] = {0};
    memcpy(expiration_date, pvd + 847, 17);
    if (strlen(expiration_date) == 17 && expiration_date[0] != '0') {
        struct tm exp_time = {0};
        parse_iso_date(expiration_date, &exp_time);
        char formatted_date[64];
        strftime(formatted_date, sizeof(formatted_date), "%Y-%m-%d %H:%M:%S",
                 &exp_time);
        printf("Expiration Date: %s\n", formatted_date);
    } else {
        printf("Expiration Date: <empty>\n");
    }

    // Volume Effective Date and Time (offset 864, length 17)
    char effective_date[18] = {0};
    memcpy(effective_date, pvd + 864, 17);
    if (strlen(effective_date) == 17 && effective_date[0] != '0') {
        struct tm eff_time = {0};
        parse_iso_date(effective_date, &eff_time);
        char formatted_date[64];
        strftime(formatted_date, sizeof(formatted_date), "%Y-%m-%d %H:%M:%S",
                 &eff_time);
        printf("Effective Date: %s\n", formatted_date);
    } else {
        printf("Effective Date: <empty>\n");
    }

    // Logical Block Size (offset 128, length 2, little-endian)
    uint16_t block_size_le = *((uint16_t*)(pvd + 128));
    printf("Logical Block Size: %u bytes\n", block_size_le);

    // Calculate volume size correctly
    uint64_t volume_size = (uint64_t)total_sectors_le * block_size_le;
    printf("Volume Size: %" PRIu64 " bytes (%.2f MB)\n", volume_size,
           volume_size / (1024.0 * 1024.0));

    // Check file size vs volume size for padding info
    int64_t file_size = platform_file_size(iso_file);
    uint64_t expected_file_size =
        (uint64_t)total_sectors_le * format->sector_size;

    if (file_size > (int64_t)expected_file_size) {
        printf("Padded: yes (%" PRId64 " bytes)\n", file_size - (int64_t)expected_file_size);
    } else {
        printf("Padded: no\n");
    }

    // Root Directory Record (offset 156, length 34)
    printf("\n%sRoot Directory Record:%s\n", blue, reset);
    printf("  Length: %u\n", pvd[156]);
    printf("  Location (LBA): %u\n", *((uint32_t*)(pvd + 158)));
    printf("  Data Length: %u\n", *((uint32_t*)(pvd + 166)));
    printf("\n");
    fclose(iso_file);
}
