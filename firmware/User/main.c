#include "stm32f10x.h"
#include "./album/album_core.h"

int main(void)
{
	AlbumCore_Init();

	while (1) {
		AlbumCore_Run();
	}
}
