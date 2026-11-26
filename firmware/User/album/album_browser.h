#ifndef __ALBUM_BROWSER_H
#define __ALBUM_BROWSER_H

#include "stm32f10x.h"
#include "ff.h"

#define BROWSER_MAX_FILES  64
#define BROWSER_FNAME_LEN  64

/* visible entries per page and layout geometry */
#define BROWSER_VISIBLE     10
#define BROWSER_LINE_HEIGHT 18
#define BROWSER_LIST_Y      18

typedef struct {
	char name[BROWSER_FNAME_LEN];
	uint32_t size;
} FileEntry;

typedef struct {
	FileEntry files[BROWSER_MAX_FILES];
	uint8_t   count;
	uint8_t   cursor;
	uint8_t   page;
	uint8_t   dirty;
} BrowserState;

void Browser_Init(void);
void Browser_Refresh(void);
void Browser_Draw(void);
void Browser_ForceDraw(void);
void Browser_HandleKey(uint8_t short1, uint8_t long1, uint8_t short2, uint8_t long2, uint8_t double2);
const char* Browser_GetSelected(void);
uint8_t Browser_GetSelectedIndex(void);
uint8_t Browser_GetCount(void);
uint8_t Browser_GetPageStart(void);
void Browser_Next(void);
void Browser_Prev(void);
void Browser_GoTo(uint8_t idx);
void Browser_NextPage(void);
void Browser_PrevPage(void);

#endif
