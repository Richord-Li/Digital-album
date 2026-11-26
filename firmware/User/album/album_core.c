#include "album_core.h"
#include "album_key.h"
#include "album_browser.h"
#include "album_serial.h"
#include "../lcd/bsp_ili9341_lcd.h"
#include "../usart/bsp_usart.h"
#include "../led/bsp_led.h"
#include "../bmp/bsp_bmp.h"
#include "../key/bsp_key.h"
#include "album_effects.h"
#include "album_utils.h"
#include "../touch/bsp_xpt2046_lcd.h"
/* iOS color palette (RGB565) */
#define iOS_WHITE  0xFFFF
#define iOS_BG     0xF79E
#define iOS_BLUE   0x019F
#define iOS_GRAY   0x8410
#define iOS_BLACK  0x0000
#define iOS_RED    0xF800
#define iOS_GREEN  0x07E0
#define iOS_ORANGE 0xFD20

/* ── Welcome screen ── */
static void show_welcome(void)
{
    ILI9341_Clear(0, 0, 240, 320);
    /* Background */
    ILI9341_DrawRectangle(0, 0, 240, 320, 1);
    /* App icon area */
    ILI9341_DrawRectangle(70, 60, 100, 64, 1);
    ILI9341_DrawRectangle(72, 62, 96, 60, 1);
    LCD_SetColors(iOS_BLUE, iOS_BLUE);
    /* Title */
    LCD_SetFont(&Font16x24);
    LCD_SetColors(iOS_BLACK, iOS_WHITE);
    ILI9341_DispString_EN(45, 140, (char*)"Photo Album");
    /* Subtitle */
    LCD_SetFont(&Font8x16);
    LCD_SetColors(iOS_GRAY, iOS_WHITE);
    ILI9341_DispString_EN(55, 172, (char*)"STM32F103VET6");
    ILI9341_DispString_EN(35, 192, (char*)"Wildfire Guide Board");
    /* Version */
    ILI9341_DispString_EN(80, 250, (char*)"v1.0");
    /* Progress dots */
    LCD_SetFont(&Font8x16);
}

/* ── Draw iOS-style top status bar ── */
static void draw_status_bar(const char *mode_text, uint16_t accent_color)
{
    char buf[32];
    ILI9341_DrawRectangle(0, 0, 240, 16, 1);
    LCD_SetFont(&Font8x16);
    LCD_SetColors(iOS_BLACK, iOS_WHITE);
    ILI9341_DispString_EN(4, 0, (char*)mode_text);
    /* Right side: battery icon placeholder */
    ILI9341_DispString_EN(200, 0, (char*)"100%");
    /* Accent line at bottom of status bar */
    ILI9341_DrawRectangle(0, 15, 240, 2, 1);
}
#include <string.h>
#include <stdio.h>

AlbumState g_album;
FATFS g_fs;
extern FIL bmpfsrc;

/* forward declarations */
static void core_enter_viewer(void);
static void core_enter_browser(void);
void core_redraw_viewer(void);
static void core_slideshow_advance(void);
static void core_enter_zoom_pan(void);
void core_redraw_zoom_pan(void);
static void core_draw_zoom_osd(void);
void core_enter_graffiti(void);
static void core_draw_graffiti_osd(void);
static void draw_thick_line(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t size);
void core_graffiti_cmd(const char *cmd, const char *arg);

static const char *effect_names[] = {"Normal", "Grayscale", "Invert", "Mosaic", "Thumbnail"};

/* graffiti state */
static int16_t g_gx = 0, g_gy = 0;
static uint16_t g_pen_colors[] = {RED, GREEN, BLUE, YELLOW, WHITE, MAGENTA, CYAN, BLACK};
static uint8_t g_pen_color_idx = 0;
static uint8_t g_graffiti_dir = 0;   /* 0=> 1=v 2=< 3=^ */
static uint8_t g_pen_up = 0;         /* 1=lifted, 0=drawing */
static uint8_t g_graffiti_shot_cnt = 0;

/* touch gesture state */
static int16_t  g_touch_start_x = 0;
static int16_t  g_touch_start_y = 0;
static uint8_t  g_touch_down    = 0;
static uint8_t  g_touch_handled = 0;
static uint32_t g_touch_cooldown_until = 0;
#define TOUCH_COOLDOWN_MS  300

/* slideshow state */
static uint32_t g_slideshow_last_tick;
static uint8_t g_effect_cursor = 0;

/* ============ TOUCH GESTURE HANDLERS ============ */

static void touch_browser_tap(uint16_t x, uint16_t y)
{
	int16_t line_idx;
	uint8_t target_idx;

	line_idx = ((int16_t)y - BROWSER_LIST_Y) / BROWSER_LINE_HEIGHT;
	printf("[BROWSE] tap y=%u line=%d pg=%d sel=%d cnt=%d\r\n", y, line_idx, Browser_GetPageStart(), Browser_GetSelectedIndex(), Browser_GetCount());
	if (line_idx < 0 || line_idx >= BROWSER_VISIBLE) return;

	target_idx = Browser_GetPageStart() + (uint8_t)line_idx;
	if (target_idx >= Browser_GetCount()) return;

	if (target_idx == Browser_GetSelectedIndex()) {
		printf("[BROWSE] open idx=%d\r\n", target_idx);
		core_enter_viewer();
	} else {
		printf("[BROWSE] move cursor to idx=%d\r\n", target_idx);
		Browser_GoTo(target_idx);
		Browser_Draw();
	}
}

static void touch_dispatch_tap(uint16_t x, uint16_t y)
{
	switch (g_album.current_mode) {
	case MODE_VIEWER:
		if (y < 15) {
			printf("[TOUCH] viewer top-tap, back to browser\r\n");
			core_enter_browser();
		} else if (x < 120) {
			if (g_album.file_count) {
				Browser_Prev();
				g_album.file_index = Browser_GetSelectedIndex();
				core_redraw_viewer();
			}
		} else {
			if (g_album.file_count) {
				Browser_Next();
				g_album.file_index = Browser_GetSelectedIndex();
				core_redraw_viewer();
			}
		}
		break;
	case MODE_BROWSER:
		touch_browser_tap(x, y);
		break;
	case MODE_SLIDESHOW:
		g_album.slideshow_active = !g_album.slideshow_active;
		if (g_album.slideshow_active)
			g_slideshow_last_tick = AlbumKey_GetTicks();
		printf("幻灯片 %s\r\n",
		       g_album.slideshow_active ? "继续" : "暂停");
		break;
	case MODE_INFO:
		printf("[TOUCH] info tap, returning to browser\r\n");
		core_enter_browser();
		break;
	default:
		break;
	}
}

static void touch_dispatch_swipe(int16_t dx)
{
	if (dx < 0) {
		/* left swipe  ->  next */
		switch (g_album.current_mode) {
		case MODE_BROWSER:
			Browser_NextPage();
			Browser_Draw();
			printf("左滑 下一页\r\n");
			break;
		case MODE_VIEWER:
			if (g_album.file_count == 0) return;
			Browser_Next();
			g_album.file_index = Browser_GetSelectedIndex();
			core_redraw_viewer();
			break;
		default:
			break;
		}
	} else {
		/* right swipe  ->  previous */
		switch (g_album.current_mode) {
		case MODE_BROWSER:
			Browser_PrevPage();
			Browser_Draw();
			printf("右滑 上一页\r\n");
			break;
		case MODE_VIEWER:
			if (g_album.file_count == 0) return;
			Browser_Prev();
			g_album.file_index = Browser_GetSelectedIndex();
			core_redraw_viewer();
			break;
		default:
			break;
		}
	}
}

/* ---- touch callbacks (override __weak stubs in driver) ---- */

void XPT2046_TouchDown(uint16_t x, uint16_t y)
{
	if (!g_touch_down) {
		/* first press - record origin (only once, not updated during hold) */
		g_touch_down = 1;
		g_touch_handled = 0;
		g_touch_start_x = (int16_t)x;
		g_touch_start_y = (int16_t)y;

		/* graffiti: on new stroke, move cursor to start pos without drawing */
		if (g_album.current_mode == MODE_GRAFFITI && !g_pen_up) {
			if (x < 240 && y < 320) {
				g_gx = x;
				g_gy = y;
			}
		}
	} else {
		/* graffiti mode: draw continuously while held (not first touch) */
		if (g_album.current_mode == MODE_GRAFFITI && !g_pen_up) {
			int16_t nx, ny;
			nx = (int16_t)x;
			ny = (int16_t)y;
			if (nx < 0) nx = 0;
			if (nx >= 240) nx = 239;
			if (ny < 0) ny = 0;
			if (ny >= 320) ny = 319;
			draw_thick_line(g_gx, g_gy, nx, ny, g_album.graffiti_pen_size);
			g_gx = nx;
			g_gy = ny;
		}
	}
}

void XPT2046_TouchUp(uint16_t x, uint16_t y)
{
	int16_t dx, dy;
	int16_t abs_dx, abs_dy;
	uint32_t now;

	if (!g_touch_down) return;
	g_touch_down = 0;

	if (g_touch_handled) return;

	now = AlbumKey_GetTicks();
	if (now < g_touch_cooldown_until) return;

	dx = (int16_t)x - g_touch_start_x;
	dy = (int16_t)y - g_touch_start_y;
	abs_dx = dx;
	abs_dy = dy;
	if (abs_dx < 0) abs_dx = -abs_dx;
	if (abs_dy < 0) abs_dy = -abs_dy;

	if (abs_dx > TOUCH_SWIPE_THRESHOLD && abs_dx > abs_dy) {
		/* Horizontal swipe */
		printf("[GESTURE] swipe dx=%d dy=%d mode=%d\r\n", dx, dy, g_album.current_mode);
		touch_dispatch_swipe(dx);
	} else if (abs_dy > TOUCH_SWIPE_THRESHOLD && abs_dy > abs_dx) {
		/* Vertical swipe - ignored */
		printf("[GESTURE] vert-swipe ignored dy=%d mode=%d\r\n", dy, g_album.current_mode);
	} else {
		/* Stationary tap */
		printf("[GESTURE] tap   x=%u y=%u dx=%d dy=%d mode=%d\r\n", x, y, dx, dy, g_album.current_mode);
		touch_dispatch_tap(x, y);
	}
	g_touch_handled = 1;
	g_touch_cooldown_until = now + TOUCH_COOLDOWN_MS;
}

/* ============ INIT ============ */
void AlbumCore_Init(void)
{
	FRESULT res;

	/* SysTick: 1ms tick for key scanning */
	SysTick_Config(SystemCoreClock / 1000);

	ILI9341_Init();
	LCD_SetFont(&Font8x16);
	LCD_SetColors(RED, BLACK);
	ILI9341_Clear(0, 0, LCD_X_LENGTH, LCD_Y_LENGTH);
	ILI9341_GramScan(6);

	USART_Config();
	LED_GPIO_Config();
	Key_GPIO_Config();
	AlbumKey_Init();
	XPT2046_Init();

	printf("\r\n========= 电子相册系统 =========\r\n");
	printf("输入'帮助'查看串口命令列表\r\n");

	res = f_mount(&g_fs, "0:", 1);
	if (res != FR_OK) {
		printf("SD卡挂载失败(错误码=%d) 请检查SD卡/FAT格式\r\n", res);
	} else {
		printf("SD卡挂载成功\r\n");
	}

	memset(&g_album, 0, sizeof(g_album));
	g_album.current_mode = MODE_BROWSER;
	g_album.zoom = 1.0f;
	g_album.effect_id = 0;
	g_album.slideshow_active = 0;
	g_album.slideshow_interval_s = 3;
	g_album.zoom_pan_dir = 0;
	g_album.trans_id = TRANS_NONE;

	/* Show startup screen */
	ILI9341_GramScan(6);
	ILI9341_Clear(0, 0, 240, 320);
	LCD_SetFont(&Font16x24);
	LCD_SetColors(WHITE, BLACK);
	ILI9341_DispString_EN(10, 60, "Photo Album");
	LCD_SetFont(&Font8x16);
	LCD_SetColors(GREEN, BLACK);
	ILI9341_DispString_EN(10, 100, "SD card OK");

	Browser_Init();
	Browser_Draw();
	printf("初始化完成 进入主循环\r\n");
}

/* ============ HELPERS ============ */
static void core_enter_viewer(void)
{
	const char *fname = Browser_GetSelected();
	if (!fname) return;

	snprintf(g_album.current_file, sizeof(g_album.current_file), "0:%s", fname);
	g_album.file_index = Browser_GetSelectedIndex();
	g_album.file_count = Browser_GetCount();
	g_album.current_mode = MODE_VIEWER;
	g_album.effect_id = 0;
	g_album.zoom = 1.0f;
	g_album.pan_x = 0;
	g_album.pan_y = 0;

	ILI9341_GramScan(6);
	ILI9341_Clear(0, 0, 240, 320);
	Effect_Apply(g_album.effect_id);
	LCD_Show_BMP(0, 0, g_album.current_file);
}

static void core_enter_browser(void)
{
	g_album.current_mode = MODE_BROWSER;
	Browser_ForceDraw();
}

void core_redraw_viewer(void)
{
	const char *fname;
	if (!g_album.current_file[0]) return;
	fname = Browser_GetSelected();
	if (fname)
		snprintf(g_album.current_file, sizeof(g_album.current_file), "0:%s", fname);
	ILI9341_Clear(0, 0, 240, 320);

	if (g_album.effect_id == 3) {
		LCD_Show_BMP_Mosaic(0, 0, g_album.current_file, 4);
	} else if (g_album.effect_id == 4) {
		LCD_Show_BMP_Thumbnail(0, 0, g_album.current_file, 2);
	} else {
		Effect_Apply(g_album.effect_id);
		LCD_Show_BMP(0, 0, g_album.current_file);
	}

	if (g_album.effect_id > 0) {
		LCD_SetFont(&Font8x16);
		LCD_SetColors(YELLOW, BLACK);
		ILI9341_DispString_EN(2, 302, (char *)effect_names[g_album.effect_id]);
	}
}

static void slideshow_do_transition(void)
{
	uint8_t t;
	uint16_t step, total_steps;
	uint16_t strip_w, strip_h, pos;
	uint16_t spacing, row;
	volatile uint32_t d;
	uint16_t saved_color, saved_back;

	t = g_album.trans_id;
	if (t == TRANS_NONE) return;

	LCD_GetColors(&saved_color, &saved_back);
	LCD_SetColors(BLACK, BLACK);

	if (t >= TRANS_WIPE_RIGHT && t <= TRANS_WIPE_DOWN) {
		total_steps = 20;
		strip_w = 240 / total_steps;
		strip_h = 320 / total_steps;
		for (step = 0; step < total_steps; step++) {
			switch (t) {
			case TRANS_WIPE_RIGHT:
				pos = (uint16_t)step * strip_w;
				ILI9341_Clear(pos, 0, strip_w, 320);
				break;
			case TRANS_WIPE_LEFT:
				pos = 240 - (uint16_t)(step + 1) * strip_w;
				ILI9341_Clear(pos, 0, strip_w, 320);
				break;
			case TRANS_WIPE_UP:
				pos = 320 - (uint16_t)(step + 1) * strip_h;
				ILI9341_Clear(0, pos, 240, strip_h);
				break;
			case TRANS_WIPE_DOWN:
				pos = (uint16_t)step * strip_h;
				ILI9341_Clear(0, pos, 240, strip_h);
				break;
			}
			for (d = 0; d < 80000; d++);
		}
	} else if (t == TRANS_FADE) {
		spacing = 32;
		for (step = 0; step < 3; step++) {
			for (row = 0; row < 320; row += spacing) {
				ILI9341_Clear(0, row, 240, 8);
			}
			spacing = spacing / 2;
			for (d = 0; d < 400000; d++);
		}
		ILI9341_Clear(0, 0, 240, 320);
	}

	LCD_SetTextColor(saved_color);
}

static void core_slideshow_advance(void)
{
	const char *fname;

	slideshow_do_transition();

	Browser_Next();
	g_album.file_index = Browser_GetSelectedIndex();
	fname = Browser_GetSelected();
	if (fname) {
		snprintf(g_album.current_file, sizeof(g_album.current_file), "0:%s", fname);
		ILI9341_Clear(0, 0, 240, 320);
		Effect_Apply(g_album.effect_id);
		LCD_Show_BMP(0, 0, g_album.current_file);
	}
}


/* ============ BROWSER ============ */
static void Handle_Browser(KeyEvent ev)
{
	switch (ev) {
	case KEY1_SHORT:
		Browser_HandleKey(1, 0, 0, 0, 0);
		Browser_Draw();
		break;
	case KEY1_LONG:
		Browser_Refresh();
		Browser_Draw();
		printf("文件列表已刷新\r\n");
		break;
	case KEY2_SHORT:
		core_enter_viewer();
		break;
	case KEY2_LONG:
		g_album.slideshow_active = 1;
		g_slideshow_last_tick = AlbumKey_GetTicks();
		g_album.current_mode = MODE_SLIDESHOW;
		g_album.file_index = Browser_GetSelectedIndex();
		g_album.file_count = Browser_GetCount();
		core_slideshow_advance();
		break;
	default:
		break;
	}
}

/* ============ VIEWER ============ */
static void Handle_Viewer(KeyEvent ev)
{
	switch (ev) {
	case KEY1_SHORT:
		if (g_album.file_count == 0) return;
		Browser_Prev();
		g_album.file_index = Browser_GetSelectedIndex();
		core_redraw_viewer();
		break;
	case KEY1_LONG:
		core_enter_zoom_pan();
		break;
	case KEY2_SHORT:
		if (g_album.file_count == 0) return;
		Browser_Next();
		g_album.file_index = Browser_GetSelectedIndex();
		core_redraw_viewer();
		break;
	case KEY2_LONG:
		core_enter_browser();
		break;
	default:
		break;
	}
}

/* ============ SLIDESHOW ============ */
static void Handle_Slideshow(KeyEvent ev)
{
	switch (ev) {
	case KEY1_SHORT:
		g_album.slideshow_active = !g_album.slideshow_active;
		if (g_album.slideshow_active)
			g_slideshow_last_tick = AlbumKey_GetTicks();
		printf("幻灯片 %s\r\n", g_album.slideshow_active ? "继续" : "暂停");
		/* iOS capsule indicator at top */
		{
			char _sc[16];
			ILI9341_DrawRectangle(80, 2, 80, 16, 1);
			LCD_SetFont(&Font8x16);
			LCD_SetColors(WHITE, iOS_BLUE);
			snprintf(_sc, sizeof(_sc), "SLIDE %ds", g_album.slideshow_interval_s);
			ILI9341_DispString_EN(86, 1, _sc);
		}
		break;
	case KEY1_LONG:
		g_album.slideshow_active = 0;
		core_enter_browser();
		break;
	case KEY2_SHORT:
		if (g_album.slideshow_interval_s > 1)
			g_album.slideshow_interval_s--;
		printf("间隔=%d秒\r\n", g_album.slideshow_interval_s);
		break;
	case KEY2_LONG:
		if (g_album.slideshow_interval_s < 30)
			g_album.slideshow_interval_s++;
		printf("间隔=%d秒\r\n", g_album.slideshow_interval_s);
		break;
	default:
		break;
	}
}

static void Slideshow_Tick(void)
{
	uint32_t now;
	if (!g_album.slideshow_active) return;
	now = AlbumKey_GetTicks();
	if (now - g_slideshow_last_tick >= (uint32_t)g_album.slideshow_interval_s * 1000) {
		g_slideshow_last_tick = now;
		core_slideshow_advance();
	}
}

/* ============ EFFECT SELECT ============ */

static void Handle_EffectSelect(KeyEvent ev)
{
	uint8_t i;
	switch (ev) {
	case KEY1_SHORT:
		g_effect_cursor = (g_effect_cursor + 1) % 5;
		for (i = 0; i < 5; i++) {
			LCD_SetColors((i == g_effect_cursor) ? BLACK : WHITE,
			              (i == g_effect_cursor) ? GREEN : BLACK);
			ILI9341_DispStringLine_EN(2 + i, (char *)effect_names[i]);
		}
		break;
	case KEY1_LONG:
		g_album.current_mode = MODE_VIEWER;
		return;
	case KEY2_SHORT:
		g_album.effect_id = g_effect_cursor;
		g_album.current_mode = MODE_VIEWER;
		core_redraw_viewer();
		break;
	default:
		break;
	}
}

/* ============ ZOOM/PAN ============ */
static void core_draw_zoom_osd(void)
{
	char buf[24];
	int z_intpart, z_fracpart;
	static const char dir_chars[4] = {'>', 'v', '<', '^'};

	z_intpart = (int)g_album.zoom;
	z_fracpart = (int)((g_album.zoom - (float)z_intpart) * 100.0f + 0.5f);
	if (z_fracpart >= 100) { z_intpart++; z_fracpart -= 100; }

	LCD_SetFont(&Font8x16);
	LCD_SetColors(YELLOW, BLACK);
	snprintf(buf, sizeof(buf), "x%d.%02d %c", z_intpart, z_fracpart,
	         dir_chars[g_album.zoom_pan_dir]);
	ILI9341_DispString_EN(0, 304, buf);
}

void core_redraw_zoom_pan(void)
{
	int name_x;
	const char *name;
	ILI9341_GramScan(6);
	ILI9341_Clear(0, 0, 240, 320);
	Effect_Apply(g_album.effect_id);
	LCD_Show_BMP_Zoom(0, 0, g_album.current_file,
	                  g_album.zoom, g_album.pan_x, g_album.pan_y);
	core_draw_zoom_osd();
	/* effect label at bottom-right */
	if (g_album.effect_id > 0 && g_album.effect_id <= 4) {
		name = effect_names[g_album.effect_id];
		name_x = 240 - 8 * (int)strlen(name) - 2;
		LCD_SetFont(&Font8x16);
		LCD_SetColors(YELLOW, BLACK);
		ILI9341_DispString_EN((uint16_t)name_x, 304, (char *)name);
	}
}

static void core_enter_zoom_pan(void)
{
	FRESULT res;
	BITMAPFILEHEADER bitHead;
	BITMAPINFOHEADER bitInfoHead;
	WORD fileType;
	unsigned int read_num;
	int img_w, img_h;
	float vw, vh;

	if (!g_album.current_file[0]) return;

	res = f_open(&bmpfsrc, g_album.current_file, FA_OPEN_EXISTING | FA_READ);
	if (res != FR_OK) return;

	f_read(&bmpfsrc, &fileType, sizeof(WORD), &read_num);
	if (fileType != 0x4d42) { f_close(&bmpfsrc); return; }

	f_read(&bmpfsrc, &bitHead, sizeof(tagBITMAPFILEHEADER), &read_num);
	f_read(&bmpfsrc, &bitInfoHead, sizeof(BITMAPINFOHEADER), &read_num);
	f_close(&bmpfsrc);

	img_w = bitInfoHead.biWidth;
	img_h = bitInfoHead.biHeight;

	/* center viewport on image */
	vw = 240.0f / g_album.zoom;
	vh = 320.0f / g_album.zoom;
	g_album.pan_x = (int16_t)(((float)img_w - vw) / 2.0f);
	g_album.pan_y = (int16_t)(((float)img_h - vh) / 2.0f);
	g_album.zoom_pan_dir = 0;
	g_album.prev_mode = MODE_VIEWER;
	g_album.current_mode = MODE_ZOOM_PAN;

	core_redraw_zoom_pan();
	printf("缩放模式 缩放=%.2f 平移=%d,%d\r\n",
	       g_album.zoom, g_album.pan_x, g_album.pan_y);
}

static void Handle_ZoomPan(KeyEvent ev)
{
	int16_t pan_step;

	pan_step = (int16_t)(20.0f / g_album.zoom);
	if (pan_step < 1) pan_step = 1;

	switch (ev) {
	case KEY1_SHORT:
		switch (g_album.zoom_pan_dir) {
		case 0: g_album.pan_x -= pan_step; break; /* > scroll right */
		case 1: g_album.pan_y -= pan_step; break; /* v scroll down  */
		case 2: g_album.pan_x += pan_step; break; /* < scroll left  */
		case 3: g_album.pan_y += pan_step; break; /* ^ scroll up    */
		}
		core_redraw_zoom_pan();
		printf("平移=%d,%d 方向=%d\r\n",
		       g_album.pan_x, g_album.pan_y, g_album.zoom_pan_dir);
		break;

	case KEY1_LONG:
		g_album.zoom_pan_dir = (g_album.zoom_pan_dir + 1) & 3;
		core_redraw_zoom_pan();
		printf("方向=%d\r\n", g_album.zoom_pan_dir);
		break;

	case KEY2_SHORT:
	{
		float old_zoom, center_sx, center_sy;
		old_zoom = g_album.zoom;
		if      (g_album.zoom >= 3.9f) g_album.zoom = 0.25f;
		else if (g_album.zoom >= 1.9f) g_album.zoom = 4.0f;
		else if (g_album.zoom >= 0.9f) g_album.zoom = 2.0f;
		else if (g_album.zoom >= 0.4f) g_album.zoom = 1.0f;
		else                           g_album.zoom = 0.5f;
		center_sx = (float)g_album.pan_x + 120.0f / old_zoom;
		center_sy = (float)g_album.pan_y + 160.0f / old_zoom;
		g_album.pan_x = (int16_t)(center_sx - 120.0f / g_album.zoom);
		g_album.pan_y = (int16_t)(center_sy - 160.0f / g_album.zoom);
		core_redraw_zoom_pan();
		printf("缩放=%.2f\r\n", g_album.zoom);
		break;
	}

	case KEY2_LONG:
		{
			const char *fn;
			fn = Browser_GetSelected();
			if (fn) {
				snprintf(g_album.current_file, sizeof(g_album.current_file), "0:%s", fn);
				g_album.file_index = Browser_GetSelectedIndex();
				g_album.file_count = Browser_GetCount();
			}
		}
		g_album.current_mode = MODE_VIEWER;
		g_album.zoom = 1.0f;
		g_album.pan_x = 0;
		g_album.pan_y = 0;
		ILI9341_GramScan(6);
		core_redraw_viewer();
		printf("已退出缩放\r\n");
		break;

	default:
		break;
	}
}

/* ============ GRAFFITI ============ */
static void draw_thick_line(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t size)
{
	int16_t dx, dy, sx, sy, err, e2;
	int16_t x, y;
	int16_t hs;

	x = x0;
	y = y0;
	dx = x1 - x0;
	dy = y1 - y0;
	if (dx < 0) dx = -dx;
	if (dy < 0) dy = -dy;
	sx = (x0 < x1) ? 1 : -1;
	sy = (y0 < y1) ? 1 : -1;

	if (dx > dy)
		err = dx / 2;
	else
		err = -dy / 2;

	hs = (int16_t)(size / 2);

	for (;;) {
		if (size == 1) {
			ILI9341_SetPointPixel(x, y);
		} else {
			ILI9341_DrawRectangle(x - hs, y - hs, size, size, 1);
		}
		if (x == x1 && y == y1) break;
		e2 = err;
		if (e2 > -dx) { err -= dy; x += sx; }
		if (e2 < dy)  { err += dx; y += sy; }
	}
}

static void core_draw_graffiti_osd(void)
{
	char buf[32];
	static const char dir_chars[4] = {'>', 'v', '<', '^'};
	static const char *color_short[] = {"R","G","B","Y","W","M","C","K"};
	uint8_t d;
	char pen_str[4];
	uint16_t saved_color, saved_back;

	d = g_graffiti_dir;
	if (g_pen_up)
		snprintf(pen_str, sizeof(pen_str), "UP");
	else
		snprintf(pen_str, sizeof(pen_str), "%dpx", g_album.graffiti_pen_size);

	snprintf(buf, sizeof(buf), "%c %s %s",
	         dir_chars[d], color_short[g_pen_color_idx], pen_str);

	LCD_GetColors(&saved_color, &saved_back);
	LCD_SetFont(&Font8x16);
	LCD_SetColors(YELLOW, BLACK);
	ILI9341_DispString_EN(0, 304, buf);
	LCD_SetTextColor(saved_color);
}

void core_enter_graffiti(void)
{
	g_album.current_mode = MODE_GRAFFITI;
	g_gx = 120;
	g_gy = 160;
	g_graffiti_dir = 0;
	g_pen_color_idx = 0;
	g_pen_up = 0;
	g_album.graffiti_pen_size = 2;
	LCD_SetTextColor(g_pen_colors[0]);
	core_draw_graffiti_osd();
	printf("已进入涂鸦模式\r\n");
}

void core_graffiti_cmd(const char *cmd, const char *arg)
{
	if (strcmp(cmd, "涂鸦") == 0) {
		if (arg && strcmp(arg, "关") == 0) {
			char fname[64];
			g_graffiti_shot_cnt++;
			snprintf(fname, sizeof(fname), "0:grf_%d.bmp", g_graffiti_shot_cnt);
			ILI9341_GramScan(6);
			if (Screen_Shot(0, 0, LCD_X_LENGTH, LCD_Y_LENGTH, fname) == 0) {
				printf("已保存 %s\r\n", fname);
				LED_GREEN;
			} else {
				printf("错误 保存失败\r\n");
				LED_RED;
			}
			g_album.current_mode = MODE_VIEWER;
			core_redraw_viewer();
		} else {
			printf("错误 用法: 涂鸦 关\r\n");
		}
	} else if (strcmp(cmd, "画笔") == 0) {
		if (!arg) return;
		if (strcmp(arg, "起") == 0) {
			g_pen_up = 1;
			core_draw_graffiti_osd();
			printf("画笔已提起\r\n");
		} else if (strcmp(arg, "落") == 0) {
			g_pen_up = 0;
			core_draw_graffiti_osd();
			printf("画笔已落下\r\n");
		} else if (strncmp(arg, "粗细 ", 5) == 0) {
			int sz = atoi(arg + 5);
			if (sz < 1) sz = 1;
			if (sz > 10) sz = 10;
			g_album.graffiti_pen_size = (uint8_t)sz;
			core_draw_graffiti_osd();
			printf("画笔粗细=%d\r\n", sz);
		} else if (strncmp(arg, "颜色 ", 6) == 0) {
			const char *cn = arg + 6;
			if (cn[0] >= '0' && cn[0] <= '9') {
				int ci = atoi(cn);
				if (ci >= 0 && ci <= 7) {
					g_pen_color_idx = (uint8_t)ci;
					LCD_SetTextColor(g_pen_colors[g_pen_color_idx]);
					core_draw_graffiti_osd();
				}
			} else {
				static const char *names[] = {"红","绿","蓝","黄","白","紫","青","黑"};
				uint8_t ci;
				for (ci = 0; ci < 8; ci++) {
					if (strcmp(cn, names[ci]) == 0) {
						g_pen_color_idx = ci;
						LCD_SetTextColor(g_pen_colors[ci]);
						core_draw_graffiti_osd();
						break;
					}
				}
			}
			printf("画笔颜色=%d\r\n", g_pen_color_idx);
		} else {
			printf("错误 用法: 画笔 起|落|粗细 N|颜色 N\r\n");
		}
	} else if (strcmp(cmd, "移动") == 0 && arg) {
		char *sp;
		int16_t tx, ty;
		sp = strchr(arg, ' ');
		if (sp) {
			*sp = '\0';
			tx = (int16_t)atoi(arg);
			ty = (int16_t)atoi(sp + 1);
			if (tx >= 0 && tx < 240 && ty >= 0 && ty < 320) {
				g_gx = tx;
				g_gy = ty;
			}
			printf("已移动到 %d %d\r\n", tx, ty);
		} else {
			printf("错误 用法: 移动 x y\r\n");
		}
	} else {
		printf("错误 未知涂鸦命令\r\n");
	}
}

static void Handle_Graffiti(KeyEvent ev)
{
	int16_t nx, ny;
	char fname[64];

	switch (ev) {
	case KEY1_SHORT:
		nx = g_gx;
		ny = g_gy;
		switch (g_graffiti_dir) {
		case 0: nx += (int16_t)g_album.graffiti_pen_size; break;
		case 1: ny += (int16_t)g_album.graffiti_pen_size; break;
		case 2: nx -= (int16_t)g_album.graffiti_pen_size; break;
		case 3: ny -= (int16_t)g_album.graffiti_pen_size; break;
		}
		if (nx < 0) nx = 0;
		if (nx >= 240) nx = 239;
		if (ny < 0) ny = 0;
		if (ny >= 320) ny = 319;
		if (!g_pen_up) {
			draw_thick_line(g_gx, g_gy, nx, ny, g_album.graffiti_pen_size);
		}
		g_gx = nx;
		g_gy = ny;
		break;
	case KEY1_LONG:
		g_graffiti_dir = (g_graffiti_dir + 1) % 4;
		core_draw_graffiti_osd();
		break;
	case KEY2_SHORT:
		g_pen_color_idx = (g_pen_color_idx + 1) % 8;
		LCD_SetTextColor(g_pen_colors[g_pen_color_idx]);
		core_draw_graffiti_osd();
		break;
	case KEY2_LONG:
		g_graffiti_shot_cnt++;
		snprintf(fname, sizeof(fname), "0:grf_%d.bmp", g_graffiti_shot_cnt);
		ILI9341_GramScan(6);
		if (Screen_Shot(0, 0, LCD_X_LENGTH, LCD_Y_LENGTH, fname) == 0) {
			printf("已保存 %s\r\n", fname);
			LED_GREEN;
		} else {
			printf("错误 保存失败\r\n");
			LED_RED;
		}
		g_album.current_mode = MODE_VIEWER;
		core_redraw_viewer();
		break;
	default:
		break;
	}
}
/* ============ INFO OVERLAY ============ */
static void Handle_Info(KeyEvent ev)
{
	printf("[INFO] key ev=%d, returning to browser\r\n", ev);
	core_enter_browser();
}

/* ============ MENU ============ */
static void Handle_Menu(KeyEvent ev)
{
	(void)ev;
}

/* ============ MAIN LOOP ============ */
void AlbumCore_Run(void)
{
	KeyEvent ev;

	AlbumKey_Poll();
	ev = AlbumKey_GetEvent();

	/* heartbeat every ~2s for debug */
	//{
		//static uint32_t last_hb;
		//uint32_t now = AlbumKey_GetTicks();
		//if (now - last_hb > 2000) {
			//last_hb = now;
			//printf("[HB] mode=%d ev=%d K1=%d K2=%d PE4=%d ev_cnt=%lu\r\n", g_album.current_mode,
		    //   ev != KEY_NONE,
		      // GPIO_ReadInputDataBit(KEY1_GPIO_PORT, KEY1_GPIO_PIN),
		       //GPIO_ReadInputDataBit(KEY2_GPIO_PORT, KEY2_GPIO_PIN),
		       //GPIO_ReadInputDataBit(GPIOE, GPIO_Pin_4),
		       //g_key_event_count);
		//}
	//}

	if (ev != KEY_NONE) {
		printf("[KEY] ev=%d mode=%d\r\n", ev, g_album.current_mode);
		switch (g_album.current_mode) {
		case MODE_BROWSER:      Handle_Browser(ev);      break;
		case MODE_VIEWER:       Handle_Viewer(ev);       break;
		case MODE_SLIDESHOW:    Handle_Slideshow(ev);    break;
		case MODE_EFFECT_SELECT: Handle_EffectSelect(ev); break;
		case MODE_ZOOM_PAN:     Handle_ZoomPan(ev);      break;
		case MODE_GRAFFITI:     Handle_Graffiti(ev);     break;
		case MODE_INFO:         Handle_Info(ev);         break;
		case MODE_MENU:         Handle_Menu(ev);         break;
		}
	}


	if (g_album.current_mode == MODE_SLIDESHOW)
		Slideshow_Tick();

	Serial_Poll();
	XPT2046_TouchEvenHandler();
}
