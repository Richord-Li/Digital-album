#include "album_utils.h"

uint8_t is_bmp_file(const char *name)
{
	const char *dot = NULL;
	const char *p = name;

	while (*p) {
		if (*p == '.') dot = p;
		p++;
	}
	if (!dot) return 0;

	if ((dot[1] == 'b' || dot[1] == 'B') &&
	    (dot[2] == 'm' || dot[2] == 'M') &&
	    (dot[3] == 'p' || dot[3] == 'P') &&
	     dot[4] == '\0')
		return 1;
	return 0;
}

uint8_t parse_date_from_filename(const char *name, char *date_buf, uint8_t buf_size)
{
	const char *p = name;
	uint8_t digit_count = 0;
	const char *date_start = NULL;

	while (*p) {
		if (*p >= '0' && *p <= '9') {
			if (digit_count == 0) date_start = p;
			digit_count++;
		} else if (*p == '_' || *p == '-') {
			if (digit_count >= 8) break;
		} else {
			digit_count = 0;
			date_start = NULL;
		}
		p++;
	}

	if (digit_count >= 8 && date_start && buf_size > 16) {
		uint8_t i;
		for (i = 0; i < 8 && i < buf_size - 1; i++)
			date_buf[i] = date_start[i];
		if (digit_count >= 12) {
			date_buf[8] = '_';
			for (i = 0; i < 4 && i + 9 < buf_size - 1; i++)
				date_buf[9 + i] = date_start[8 + i];
			date_buf[13] = '\0';
		} else {
			date_buf[8] = '\0';
		}
		return 1;
	}
	if (buf_size > 0) date_buf[0] = '\0';
	return 0;
}

void format_file_size(uint32_t size, char *buf, uint8_t buf_size)
{
	if (size < 1024)
		snprintf(buf, buf_size, "%luB", size);
	else if (size < 1024 * 1024)
		snprintf(buf, buf_size, "%luKB", size / 1024);
	else
		snprintf(buf, buf_size, "%luMB", size / (1024 * 1024));
}
