#ifndef __ALBUM_UTILS_H
#define __ALBUM_UTILS_H

#include "stm32f10x.h"
#include <string.h>
#include <stdio.h>

uint8_t is_bmp_file(const char *name);
uint8_t parse_date_from_filename(const char *name, char *date_buf, uint8_t buf_size);
void format_file_size(uint32_t size, char *buf, uint8_t buf_size);

#endif
