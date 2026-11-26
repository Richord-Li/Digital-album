#include "album_menu.h"
#include "../lcd/bsp_ili9341_lcd.h"
#include <string.h>
#include <stdio.h>

void Menu_Init(Menu *m, MenuItem *items, uint8_t total, const char *title)
{
	uint8_t i;
	m->items = items;
	m->total = total;
	m->cursor = 0;
	m->page = 0;
	m->items_per_page = MENU_ITEMS_PER_PAGE;
	memset(m->title, 0, sizeof(m->title));
	if (title) {
		for (i = 0; i < 31 && title[i]; i++) m->title[i] = title[i];
	}
}

void Menu_Draw(Menu *m)
{
	uint8_t i, start, end, visible, rel;
	uint16_t y, line_h, list_start_y;
	char buf[40];

	LCD_SetFont(&Font16x24);
	line_h = 24;
	LCD_SetColors(WHITE, BLACK);
	ILI9341_Clear(0, 0, 240, 320);

	if (m->title[0]) {
		LCD_SetColors(CYAN, BLACK);
		ILI9341_DispString_EN(0, 0, m->title);
	}

	list_start_y = m->title[0] ? line_h + 4 : 0;
	visible = m->items_per_page;
	if (list_start_y + visible * line_h > 320)
		visible = (320 - list_start_y) / line_h;
	m->items_per_page = visible;

	start = m->page * visible;
	end = start + visible;
	if (end > m->total) end = m->total;

	for (i = start; i < end; i++) {
		rel = i - start;
		y = list_start_y + rel * line_h;
		if (i == m->cursor) {
			LCD_SetColors(BLACK, GREEN);
		} else {
			LCD_SetColors(WHITE, BLACK);
		}
		snprintf(buf, sizeof(buf), "%-20s", m->items[i].text);
		ILI9341_DispString_EN(0, y, buf);
		if (m->items[i].detail[0]) {
			LCD_SetColors(GREY, BLACK);
			ILI9341_DispString_EN(170, y, m->items[i].detail);
		}
		LCD_SetColors(WHITE, BLACK);
	}

	LCD_SetFont(&Font8x16);
	LCD_SetColors(GREY, BLACK);
	snprintf(buf, sizeof(buf), "Pg %d/%d   items:%d",
	         m->page + 1,
	         (m->total + visible - 1) / visible,
	         m->total);
	ILI9341_DispString_EN(0, 304, buf);

	LCD_SetFont(&Font16x24);
}

void Menu_HandleKey(Menu *m, uint8_t key_short, uint8_t key_long, uint8_t *selected)
{
	uint8_t visible = m->items_per_page;

	if (key_short == 1) {
		if (m->cursor < m->total - 1) {
			m->cursor++;
			if (m->cursor >= (m->page + 1) * visible && m->cursor < m->total)
				m->page++;
		}
	} else if (key_long == 1) {
		if (m->cursor >= 10)
			m->cursor -= 10;
		else
			m->cursor = 0;
		if (m->cursor / visible != m->page)
			m->page = m->cursor / visible;
	} else if (key_short == 2) {
		if (selected) *selected = 1;
	} else if (key_long == 2) {
		if (selected) *selected = 2;
	}
}

void Menu_SetCursor(Menu *m, uint8_t idx)
{
	if (idx < m->total) {
		m->cursor = idx;
		m->page = idx / m->items_per_page;
	}
}
