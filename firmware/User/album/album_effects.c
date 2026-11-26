#include "album_effects.h"
#include "../bmp/bsp_bmp.h"
#include "../lcd/bsp_ili9341_lcd.h"
#include "ff.h"
#include <string.h>

void Effect_Grayscale(uint8_t *r, uint8_t *g, uint8_t *b)
{
	uint8_t gray = (uint8_t)(((uint16_t)(*r) * 30 + (uint16_t)(*g) * 59 + (uint16_t)(*b) * 11) / 100);
	*r = gray;
	*g = gray;
	*b = gray;
}

void Effect_Invert(uint8_t *r, uint8_t *g, uint8_t *b)
{
	*r = 255 - *r;
	*g = 255 - *g;
	*b = 255 - *b;
}

void Effect_None(uint8_t *r, uint8_t *g, uint8_t *b)
{
	(void)r; (void)g; (void)b;
}

void Effect_Apply(uint8_t effect_id)
{
	switch (effect_id) {
	case 0: g_bmp_pixel_filter = NULL;           break;
	case 1: g_bmp_pixel_filter = Effect_Grayscale; break;
	case 2: g_bmp_pixel_filter = Effect_Invert;    break;
	default: g_bmp_pixel_filter = NULL; break;
	}
}

void LCD_Show_BMP_Mosaic(uint16_t x, uint16_t y, const char *pic_name, uint8_t block_size)
{
	FIL fp;
	FRESULT res;
	uint16_t fileType;
	BITMAPFILEHEADER bitHead;
	BITMAPINFOHEADER bitInfoHead;
	unsigned int read_num;
	uint8_t pRow[960];
	int i, j, bi, bj, width, height, l_width, bpp_bytes;
	int src_row, k;
	uint8_t bh, bw;
	uint32_t sum_r, sum_g, sum_b;
	uint16_t count;
	uint8_t avg_r, avg_g, avg_b;
	uint16_t block_color;
	int fy, fx;
	int offset_x, offset_y;

	if (block_size < 2) block_size = 2;
	if (block_size > 32) block_size = 32;

	res = f_open(&fp, pic_name, FA_OPEN_EXISTING | FA_READ);
	if (res != FR_OK) return;

	f_read(&fp, &fileType, sizeof(uint16_t), &read_num);
	if (fileType != 0x4d42) { f_close(&fp); return; }

	f_read(&fp, &bitHead, sizeof(bitHead), &read_num);
	f_read(&fp, &bitInfoHead, sizeof(bitInfoHead), &read_num);

	width = bitInfoHead.biWidth;
	height = bitInfoHead.biHeight;

	offset_x = (width  < 240) ? ((240 - width)  / 2) : 0;
	offset_y = (height < 320) ? ((320 - height) / 2) : 0;
	bpp_bytes = bitInfoHead.biBitCount / 8;
	l_width = WIDTHBYTES(width * bitInfoHead.biBitCount);

	if (l_width > 960) { f_close(&fp); return; }

	ILI9341_OpenWindow(x + offset_x, y + offset_y, width, height);
	ILI9341_Write_Cmd(CMD_SetPixel);

	for (i = 0; i < height; i += block_size) {
		bh = block_size;
		if (i + bh > height) bh = height - i;

		for (j = 0; j < width; j += block_size) {
			bw = block_size;
			if (j + bw > width) bw = width - j;

			sum_r = 0; sum_g = 0; sum_b = 0;
			count = 0;

			for (bi = 0; bi < bh; bi++) {
				src_row = height - (i + bi) - 1;
				f_lseek(&fp, bitHead.bfOffBits + src_row * l_width);
				f_read(&fp, pRow, l_width, &read_num);

				for (bj = 0; bj < bw; bj++) {
					k = (j + bj) * bpp_bytes;
					sum_b += pRow[k];
					sum_g += pRow[k + 1];
					sum_r += pRow[k + 2];
					count++;
				}
			}

			avg_r = (uint8_t)(sum_r / count);
			avg_g = (uint8_t)(sum_g / count);
			avg_b = (uint8_t)(sum_b / count);
			block_color = RGB24TORGB16(avg_r, avg_g, avg_b);

			LCD_SetTextColor(block_color);
			for (fy = 0; fy < bh; fy++) {
				for (fx = 0; fx < bw; fx++) {
					ILI9341_SetPointPixel(x + offset_x + j + fx, y + offset_y + i + fy);
				}
			}
		}
	}

	f_close(&fp);
}

void LCD_Show_BMP_Thumbnail(uint16_t x, uint16_t y, const char *pic_name, uint8_t scale)
{
	FIL fp;
	FRESULT res;
	uint16_t fileType;
	BITMAPFILEHEADER bitHead;
	BITMAPINFOHEADER bitInfoHead;
	unsigned int read_num;
	uint8_t pRow[960];
	int width, height, l_width, bpp_bytes;
	int out_w, out_h, i, j;
	int src_row, k;
	uint8_t r, g, b;
	int offset_x, offset_y;

	if (scale < 2) scale = 2;
	if (scale > 8) scale = 8;

	res = f_open(&fp, pic_name, FA_OPEN_EXISTING | FA_READ);
	if (res != FR_OK) return;

	f_read(&fp, &fileType, sizeof(uint16_t), &read_num);
	if (fileType != 0x4d42) { f_close(&fp); return; }

	f_read(&fp, &bitHead, sizeof(bitHead), &read_num);
	f_read(&fp, &bitInfoHead, sizeof(bitInfoHead), &read_num);

	width = bitInfoHead.biWidth;
	height = bitInfoHead.biHeight;
	bpp_bytes = bitInfoHead.biBitCount / 8;
	l_width = WIDTHBYTES(width * bitInfoHead.biBitCount);

	if (l_width > 960) { f_close(&fp); return; }

	out_w = width / scale;
	out_h = height / scale;

	offset_x = (out_w < 240) ? ((240 - out_w) / 2) : 0;
	offset_y = (out_h < 320) ? ((320 - out_h) / 2) : 0;

	ILI9341_OpenWindow(x + offset_x, y + offset_y, out_w, out_h);
	ILI9341_Write_Cmd(CMD_SetPixel);

	for (i = 0; i < out_h; i++) {
		src_row = height - (i * scale) - 1;
		f_lseek(&fp, bitHead.bfOffBits + src_row * l_width);
		f_read(&fp, pRow, l_width, &read_num);

		for (j = 0; j < out_w; j++) {
			k = (j * scale) * bpp_bytes;
			r = pRow[k + 2];
			g = pRow[k + 1];
			b = pRow[k];
			ILI9341_Write_Data(RGB24TORGB16(r, g, b));
		}
	}

	f_close(&fp);
}
