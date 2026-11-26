#ifndef __ALBUM_EFFECTS_H
#define __ALBUM_EFFECTS_H

#include "stm32f10x.h"

void Effect_Grayscale(uint8_t *r, uint8_t *g, uint8_t *b);
void Effect_Invert(uint8_t *r, uint8_t *g, uint8_t *b);
void Effect_None(uint8_t *r, uint8_t *g, uint8_t *b);

void LCD_Show_BMP_Mosaic(uint16_t x, uint16_t y, const char *pic_name, uint8_t block_size);
void LCD_Show_BMP_Thumbnail(uint16_t x, uint16_t y, const char *pic_name, uint8_t scale);

void Effect_Apply(uint8_t effect_id);

#endif
