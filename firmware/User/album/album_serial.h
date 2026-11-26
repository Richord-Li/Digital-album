#ifndef __ALBUM_SERIAL_H
#define __ALBUM_SERIAL_H

#include "stm32f10x.h"
#include "ff.h"

void Serial_Init(void);
void Serial_Poll(void);
void Serial_SetFattime(DWORD t);

#endif
