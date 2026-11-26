#ifndef __ALBUM_MENU_H
#define __ALBUM_MENU_H

#include "stm32f10x.h"

#define MENU_ITEMS_PER_PAGE  8
#define MENU_ITEM_MAX_LEN    32

typedef struct {
	char text[MENU_ITEM_MAX_LEN];
	char detail[MENU_ITEM_MAX_LEN];
} MenuItem;

typedef struct {
	MenuItem *items;
	uint8_t  total;
	uint8_t  cursor;
	uint8_t  page;
	uint8_t  items_per_page;
	char     title[32];
} Menu;

void  Menu_Init(Menu *m, MenuItem *items, uint8_t total, const char *title);
void  Menu_Draw(Menu *m);
void  Menu_HandleKey(Menu *m, uint8_t key_short, uint8_t key_long, uint8_t *selected);
void  Menu_SetCursor(Menu *m, uint8_t idx);

#endif
