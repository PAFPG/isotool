#ifndef ISO_VOLUME_H
#define ISO_VOLUME_H

#include "image_format.h"

void display_iso_info(const ImageFormat* format, const char* path);
int verify_iso_structure(const ImageFormat* format, FILE* file, uint64_t image_sectors);
void print_iso_structure_result(int ok);

#endif
