#ifndef __ALBUM_CORE_H
#define __ALBUM_CORE_H

#include "stm32f10x.h"
#include "ff.h"

typedef enum {
	MODE_BROWSER,
	MODE_VIEWER,
	MODE_SLIDESHOW,
	MODE_MENU,
	MODE_EFFECT_SELECT,
	MODE_ZOOM_PAN,
	MODE_GRAFFITI,
	MODE_INFO,
} AlbumMode;

typedef struct {
	AlbumMode current_mode;
	AlbumMode prev_mode;
	char current_file[256];
	int  file_index;
	int  file_count;
	float zoom;
	int16_t pan_x;
	int16_t pan_y;
	uint8_t zoom_pan_dir;   /* 0=right 1=down 2=left 3=up */
	uint8_t effect_id;
	uint8_t slideshow_active;
	uint16_t slideshow_interval_s;
	uint8_t graffiti_color_idx;
	uint8_t graffiti_pen_size;
	uint8_t trans_id;
} AlbumState;

/* transition effect IDs */
#define TRANS_NONE       0
#define TRANS_WIPE_RIGHT 1
#define TRANS_WIPE_LEFT  2
#define TRANS_WIPE_UP    3
#define TRANS_WIPE_DOWN  4
#define TRANS_FADE       5

extern AlbumState g_album;
extern FATFS g_fs;

void AlbumCore_Init(void);
void AlbumCore_Run(void);
void core_redraw_viewer(void);
void core_redraw_zoom_pan(void);
void core_enter_graffiti(void);
void core_graffiti_cmd(const char *cmd, const char *arg);

#endif
