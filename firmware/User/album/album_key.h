#ifndef __ALBUM_KEY_H
#define __ALBUM_KEY_H

#include "stm32f10x.h"

typedef enum {
	KEY_NONE = 0,
	KEY1_SHORT,
	KEY1_LONG,
	KEY1_DOUBLE,
	KEY1_HOLD,
	KEY2_SHORT,
	KEY2_LONG,
	KEY2_DOUBLE,
	KEY2_HOLD,
} KeyEvent;

void AlbumKey_Init(void);
void AlbumKey_Tick(void);
void AlbumKey_Poll(void);
KeyEvent AlbumKey_GetEvent(void);
void AlbumKey_Flush(void);
uint32_t AlbumKey_GetTicks(void);

extern volatile uint32_t g_key_event_count;

#endif
