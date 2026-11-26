/**
 * album_browser.c — iOS Style File Browser
 * White bg, gray separators, blue (#007AFF) selection, rounded card feel
 */
#include "album_browser.h"
#include "album_utils.h"
#include "../lcd/bsp_ili9341_lcd.h"
#include <string.h>
#include <stdio.h>

/* iOS color palette (RGB565) */
#define iOS_BG       0xFFFF  /* white */
#define iOS_CARD_BG  0xF79E  /* #F2F2F7 light gray card */
#define iOS_BLUE     0x019F  /* #007AFF */
#define iOS_GRAY     0x8410  /* #8E8E93 */
#define iOS_BLACK    0x0000
#define iOS_RED      0xF800
#define iOS_SEP      0xE71C  /* #C6C6C8 separator */

extern FATFS g_fs;
static BrowserState g_browser;

/* ── Draw top status/nav bar ── */
static void draw_nav_bar(const char *title, uint8_t right_en)
{
    ILI9341_DrawRectangle(0, 0, 240, 28, 1);
    ILI9341_DrawRectangle(0, 27, 240, 1, 1);
    LCD_SetColors(iOS_BLACK, iOS_BG);
    /* Back chevron never empty — space filler if not needed */
    LCD_SetFont(&Font8x16);
    LCD_SetColors(iOS_BLUE, iOS_BG);
    ILI9341_DispString_EN(2, 6, (char *)"<");
    /* Title centered */
    LCD_SetColors(iOS_BLACK, iOS_BG);
    ILI9341_DispString_EN(80, 6, (char *)title);
    /* Right hint */
    if (right_en) {
        LCD_SetColors(iOS_BLUE, iOS_BG);
        ILI9341_DispString_EN(210, 6, (char *)"...");
    }
    LCD_SetFont(&Font8x16);
}

/* ── Draw file list ── */
static void draw_file_list(void)
{
    uint8_t i, start, end, visible, rel;
    uint16_t y;
    char buf[32], sizestr[12];
    uint8_t name_len, j, k;
    uint16_t card_y, card_h = 30;

    visible = 9;
    ILI9341_Clear(0, 0, 240, 320);

    draw_nav_bar("Files", 0);

    if (g_browser.count == 0) {
        LCD_SetColors(iOS_GRAY, iOS_BG);
        LCD_SetFont(&Font8x16);
        ILI9341_DispString_EN(50, 140, (char *)"No BMP files");
        ILI9341_DispString_EN(40, 162, (char *)"Place .bmp on SD root");
        return;
    }

    start = g_browser.page * visible;
    end = start + visible;
    if (end > g_browser.count) end = g_browser.count;

    for (i = start; i < end; i++) {
        rel = i - start;
        card_y = 30 + rel * (card_h + 4);
        y = card_y + 8;

        /* iOS card background */
        if (i == g_browser.cursor) {
            /* Blue selection */
            ILI9341_DrawRectangle(4, card_y, 232, card_h, 1);
            ILI9341_DrawRectangle(4, card_y, 232, card_h, 1);
            LCD_SetColors(iOS_BLUE, iOS_BLUE);
            ILI9341_DrawRectangle(4, card_y, 232, card_h, 1);
            LCD_SetColors(WHITE, iOS_BLUE);
        } else {
            /* Light gray card */
            ILI9341_DrawRectangle(4, card_y, 232, card_h, 1);
            LCD_SetColors(iOS_GRAY, iOS_CARD_BG);
            ILI9341_DrawRectangle(4, card_y, 232, card_h, 1);
            LCD_SetColors(iOS_BLACK, iOS_CARD_BG);
        }

        /* File name (truncate if needed) */
        name_len = strlen(g_browser.files[i].name);
        if (name_len > 22) name_len = 22;
        for (j = 0; j < name_len; j++) buf[j] = g_browser.files[i].name[j];
        buf[name_len] = '\0';
        ILI9341_DispString_EN(10, (uint16_t)y, buf);

        /* File size right-aligned */
        format_file_size(g_browser.files[i].size, sizestr, sizeof(sizestr));
        ILI9341_DispString_EN(195 - (strlen(sizestr) * 8), (uint16_t)y, sizestr);

        /* Chevron > */
        if (i == g_browser.cursor) {
            LCD_SetColors(WHITE, iOS_BLUE);
        } else {
            LCD_SetColors(iOS_GRAY, iOS_CARD_BG);
        }
        ILI9341_DispString_EN(225, (uint16_t)y, (char *)">");
    }

    /* Bottom hints */
    LCD_SetColors(iOS_GRAY, iOS_BG);
    LCD_SetFont(&Font8x16);
    snprintf(buf, sizeof(buf), "Pg %d/%d  |  %d files",
             g_browser.page + 1,
             (g_browser.count + visible - 1) / visible,
             g_browser.count);
    ILI9341_DispString_EN(4, 296, buf);
    LCD_SetColors(iOS_BLUE, iOS_BG);
    ILI9341_DispString_EN(140, 296, (char *)"K1:Move  K2:Open");

    g_browser.dirty = 0;
}

/* ── Public API ── */
void Browser_Init(void)
{
    memset(&g_browser, 0, sizeof(g_browser));
    Browser_Refresh();
}

void Browser_Refresh(void)
{
    DIR dir; FILINFO fno; FRESULT res; uint8_t len;
    g_browser.count = 0; g_browser.cursor = 0;
    g_browser.page = 0; g_browser.dirty = 1;

    res = f_opendir(&dir, "0:");
    if (res != FR_OK) return;

    while (g_browser.count < BROWSER_MAX_FILES) {
        res = f_readdir(&dir, &fno);
        if (res != FR_OK || fno.fname[0] == 0) break;
        if (fno.fattrib & AM_DIR) continue;
        if (!is_bmp_file(fno.fname)) continue;
        len = strlen(fno.fname);
        if (len >= BROWSER_FNAME_LEN) len = BROWSER_FNAME_LEN - 1;
        memcpy(g_browser.files[g_browser.count].name, fno.fname, len);
        g_browser.files[g_browser.count].name[len] = '\0';
        g_browser.files[g_browser.count].size = fno.fsize;
        g_browser.count++;
    }
    f_closedir(&dir);
}

void Browser_Draw(void)     { if (g_browser.dirty) draw_file_list(); }
void Browser_ForceDraw(void){ g_browser.dirty = 1; draw_file_list(); }

void Browser_HandleKey(uint8_t s1, uint8_t l1, uint8_t s2, uint8_t l2, uint8_t d2)
{
    uint8_t v = BROWSER_VISIBLE;
    (void)s2; (void)l2; (void)d2;
    if (s1) {
        if (g_browser.cursor < g_browser.count - 1) {
            g_browser.cursor++;
            while (g_browser.cursor >= (g_browser.page + 1) * v) g_browser.page++;
            g_browser.dirty = 1;
        }
    } else if (l1) {
        g_browser.cursor = (g_browser.cursor >= 10) ? g_browser.cursor - 10 : 0;
        g_browser.page = g_browser.cursor / v;
        g_browser.dirty = 1;
    }
}

const char* Browser_GetSelected(void)      { return (g_browser.count && g_browser.cursor < g_browser.count) ? g_browser.files[g_browser.cursor].name : NULL; }
uint8_t Browser_GetSelectedIndex(void)     { return g_browser.cursor; }
uint8_t Browser_GetCount(void)             { return g_browser.count; }
uint8_t Browser_GetPageStart(void)         { return g_browser.page * BROWSER_VISIBLE; }

void Browser_Next(void) {
    if (!g_browser.count) return;
    g_browser.cursor = (g_browser.cursor + 1) % g_browser.count;
    g_browser.page = g_browser.cursor / BROWSER_VISIBLE;
    g_browser.dirty = 1;
}
void Browser_Prev(void) {
    if (!g_browser.count) return;
    g_browser.cursor = g_browser.cursor ? g_browser.cursor - 1 : g_browser.count - 1;
    g_browser.page = g_browser.cursor / BROWSER_VISIBLE;
    g_browser.dirty = 1;
}
void Browser_GoTo(uint8_t idx) {
    if (idx < g_browser.count) { g_browser.cursor = idx; g_browser.page = idx / BROWSER_VISIBLE; g_browser.dirty = 1; }
}
void Browser_NextPage(void) {
    uint8_t tp;
    if (!g_browser.count) return;
    tp = (g_browser.count + BROWSER_VISIBLE - 1) / BROWSER_VISIBLE;
    if (g_browser.page + 1 < tp) { g_browser.page++; g_browser.cursor = g_browser.page * BROWSER_VISIBLE; g_browser.dirty = 1; }
}
void Browser_PrevPage(void) {
    if (g_browser.page > 0) { g_browser.page--; g_browser.cursor = g_browser.page * BROWSER_VISIBLE; g_browser.dirty = 1; }
}
