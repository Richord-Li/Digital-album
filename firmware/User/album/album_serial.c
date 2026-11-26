#include "album_serial.h"
#include "album_core.h"
#include "album_browser.h"
#include "album_key.h"
#include "album_utils.h"
#include "../bmp/bsp_bmp.h"
#include "../lcd/bsp_ili9341_lcd.h"
#include "../usart/bsp_usart.h"
#include "../led/bsp_led.h"
#include "ff.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

extern FATFS g_fs;
extern FIL bmpfsrc;

#define RX_BUF_SIZE 128
static char g_rx_buf[RX_BUF_SIZE];
static uint8_t g_rx_idx;

/* Global timestamp for FAT file creation (set by PC via TIME command).
   0 means unset -- fall back to weak default 2015-01-01. */
static DWORD g_fattime = 0;

void Serial_SetFattime(DWORD t)
{
	g_fattime = t;
}

/* Override weak get_fattime() in diskio.c -- called by FatFs f_open/f_close */
DWORD get_fattime(void)
{
	if (g_fattime != 0) {
		return g_fattime;
	}
	return  ((DWORD)(2015 - 1980) << 25)
	      | ((DWORD)1 << 21)
	      | ((DWORD)1 << 16)
	      | ((DWORD)0 << 11)
	      | ((DWORD)0 << 5)
	      | ((DWORD)0 >> 1);
}

static void cmd_info(const char *fname)
{
	FIL fp;
	FRESULT res;
	char path[256];
	char fname_copy[32];
	uint16_t fileType;
	uint32_t read_num;
	uint32_t bfSize, bfOffBits;
	int32_t biWidth, biHeight;
	uint16_t biBitCount;
	char date[32];

	if (!fname || fname[0] == 0) {
		printf("错误 无文件名\r\n");
		return;
	}
	/* copy arg before file ops may corrupt g_rx_buf */
	strncpy(fname_copy, fname, sizeof(fname_copy) - 1);
	fname_copy[sizeof(fname_copy) - 1] = '\0';
	fname = fname_copy;

	if (fname[0] == '0' && fname[1] == ':')
		snprintf(path, sizeof(path), "%s", fname);
	else
		snprintf(path, sizeof(path), "0:%s", fname);
	res = f_open(&fp, path, FA_OPEN_EXISTING | FA_READ);
	if (res != FR_OK) {
		printf("错误 文件未找到\r\n");
		return;
	}

	biWidth = 0;
	biHeight = 0;
	biBitCount = 0;

	f_read(&fp, &fileType, 2, &read_num);
	if (fileType != 0x4d42) {
		printf("错误 非BMP文件\r\n");
		f_close(&fp);
		return;
	}

	f_lseek(&fp, 2);
	f_read(&fp, &bfSize, 4, &read_num);
	f_lseek(&fp, 10);
	f_read(&fp, &bfOffBits, 4, &read_num);

	f_lseek(&fp, 14);
	f_read(&fp, &biWidth, 4, &read_num);
	f_read(&fp, &biHeight, 4, &read_num);
	f_lseek(&fp, 28);
	f_read(&fp, &biBitCount, 2, &read_num);
	f_close(&fp);

	/* Get FAT file date via f_stat (SD card stores modification time) */
	{
		FILINFO fno;
		if (f_stat(path, &fno) == FR_OK) {
			uint16_t yr, mo, da, hr, mi, se;
			yr = (fno.fdate >> 9) + 1980;
			mo = (fno.fdate >> 5) & 0x0F;
			da = fno.fdate & 0x1F;
			hr = (fno.ftime >> 11) & 0x1F;
			mi = (fno.ftime >> 5) & 0x3F;
			se = (fno.ftime & 0x1F) * 2;
			snprintf(date, sizeof(date), "%04u-%02u-%02u %02u:%02u:%02u",
			         yr, mo, da, hr, mi, se);
		} else {
			/* fallback: try filename-based date */
			parse_date_from_filename(fname, date, sizeof(date));
		}
	}

	printf("OK {\"file\":\"%s\",\"width\":%ld,\"height\":%ld,\"bpp\":%d,\"size\":%lu",
	       fname, biWidth, biHeight, biBitCount, bfSize);
	if (date[0])
		printf(",\"date\":\"%s\"", date);
	printf("}\r\n");
}

static void cmd_list(uint8_t page)
{
	DIR dir;
	FILINFO fno;
	FRESULT res;
	uint8_t total, per_page, start, end, idx, sent;

	total = 0;
	per_page = 8;
	start = page * per_page;
	end = start + per_page;
	idx = 0;
	sent = 0;

	res = f_opendir(&dir, "0:");
	if (res != FR_OK) {
		printf("错误 目录打开失败\r\n");
		return;
	}

	while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0]) {
		if (!(fno.fattrib & AM_DIR) && is_bmp_file(fno.fname))
			total++;
	}
	f_closedir(&dir);

	printf("OK {\"page\":%d,\"total\":%d,\"files\":[", page, total);

	res = f_opendir(&dir, "0:");
	if (res != FR_OK) return;

	while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0]) {
		if (fno.fattrib & AM_DIR) continue;
		if (!is_bmp_file(fno.fname)) continue;

		if (idx >= start && idx < end) {
			if (sent > 0) printf(",");
			printf("{\"name\":\"%s\",\"size\":%lu}", fno.fname, fno.fsize);
			sent++;
		}
		idx++;
	}
	f_closedir(&dir);
	printf("]}\r\n");
}

/* callback for LCD_ReadPixelsBulk: send one RGB565 pixel as 2 bytes over USART1 */
static void mirror_send_rgb565(uint16_t rgb565)
{
	USART_SendData(USART1, (uint8_t)(rgb565 >> 8));
	while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
	USART_SendData(USART1, (uint8_t)(rgb565 & 0xFF));
	while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
}

void Serial_Poll(void)
{
	char *cmd;
	char *arg;
	char *sp;
	uint8_t pg;
	char path[256];
	float z;
	uint16_t interval;
	FRESULT r;
	static uint32_t last_rx_time;
	static uint8_t had_rx;
	uint8_t process;
	uint32_t now;

	process = 0;

	while (USART_GetFlagStatus(USART1, USART_FLAG_RXNE) != RESET) {
		char c = USART_ReceiveData(USART1);
		last_rx_time = AlbumKey_GetTicks();
		had_rx = 1;
		if (c == '\r' || c == '\n') {
			if (g_rx_idx > 0) process = 1;
		} else if (g_rx_idx < RX_BUF_SIZE - 1) {
			g_rx_buf[g_rx_idx++] = c;
		}
	}

	/* timeout: no new char for 200ms, auto-submit */
	if (!process && had_rx && g_rx_idx > 0) {
		now = AlbumKey_GetTicks();
		if (now - last_rx_time >= 200) process = 1;
	}

	if (process) {
		g_rx_buf[g_rx_idx] = '\0';
		g_rx_idx = 0;
		had_rx = 0;
		printf("[CMD] '%s'\r\n", g_rx_buf);

		cmd = g_rx_buf;
		arg = NULL;

		while (*cmd == ' ') cmd++;

		sp = strchr(cmd, ' ');
		if (sp) {
			*sp = '\0';
			arg = sp + 1;
			while (*arg == ' ') arg++;
		}

		if (strcmp(cmd, "帮助") == 0) {
			printf("命令: 状态 列表 下一张 上一张 查看 信息 特效 缩放 幻灯片 截屏 删除 涂鸦 画笔 移动 过渡 镜像 时间 帮助\r\n");
		}
		else if (strcmp(cmd, "时间") == 0 && arg) {
			/* arg format: YYYYMMDDHHMMSS (14 digits) */
			if (strlen(arg) >= 14) {
				uint32_t yr, mo, da, hr, mi, se;
				yr = (arg[0]-'0')*1000 + (arg[1]-'0')*100 + (arg[2]-'0')*10 + (arg[3]-'0');
				mo = (arg[4]-'0')*10 + (arg[5]-'0');
				da = (arg[6]-'0')*10 + (arg[7]-'0');
				hr = (arg[8]-'0')*10 + (arg[9]-'0');
				mi = (arg[10]-'0')*10 + (arg[11]-'0');
				se = (arg[12]-'0')*10 + (arg[13]-'0');
				Serial_SetFattime(
					((DWORD)(yr - 1980) << 25)
					| ((DWORD)mo << 21)
					| ((DWORD)da << 16)
					| ((DWORD)hr << 11)
					| ((DWORD)mi << 5)
					| ((DWORD)(se / 2))
				);
				printf("时间已设置 %04u-%02u-%02u %02u:%02u:%02u\r\n",
				       yr, mo, da, hr, mi, se);
			} else {
				printf("错误 时间格式 YYYYMMDDHHMMSS\r\n");
			}
		}
		else if (strcmp(cmd, "状态") == 0) {
			printf("OK {\"mode\":\"%s\",\"file\":\"%s\",\"index\":%d,\"total\":%d,\"trans\":\"%s\"}\r\n",
			       (g_album.current_mode == MODE_BROWSER ? "browser" :
			        g_album.current_mode == MODE_VIEWER ? "viewer" :
			        g_album.current_mode == MODE_SLIDESHOW ? "slideshow" :
			        g_album.current_mode == MODE_EFFECT_SELECT ? "effect" :
			        g_album.current_mode == MODE_ZOOM_PAN ? "zoom" :
			        g_album.current_mode == MODE_GRAFFITI ? "graffiti" : "info"),
			       g_album.current_file,
			       g_album.file_index,
			       g_album.file_count,
			       (g_album.trans_id == TRANS_NONE ? "none" :
			        g_album.trans_id == TRANS_WIPE_RIGHT ? "wipe_right" :
			        g_album.trans_id == TRANS_WIPE_LEFT ? "wipe_left" :
			        g_album.trans_id == TRANS_WIPE_UP ? "wipe_up" :
			        g_album.trans_id == TRANS_WIPE_DOWN ? "wipe_down" :
			        g_album.trans_id == TRANS_FADE ? "fade" : "unknown"));
		}
		else if (strcmp(cmd, "列表") == 0) {
			pg = arg ? atoi(arg) : 0;
			cmd_list(pg);
		}
		else if (strcmp(cmd, "下一张") == 0 || strcmp(cmd, "上一张") == 0) {
			if (g_album.file_count == 0) {
				printf("错误 无文件\r\n");
			} else {
				const char *fname;
				if (strcmp(cmd, "下一张") == 0) Browser_Next();
				else Browser_Prev();
				g_album.file_index = Browser_GetSelectedIndex();
				fname = Browser_GetSelected();
				snprintf(g_album.current_file, sizeof(g_album.current_file), "0:%s", fname);
				ILI9341_GramScan(6);
				ILI9341_Clear(0, 0, 240, 320);
				if (g_album.effect_id == 3) {
					LCD_Show_BMP_Mosaic(0, 0, g_album.current_file, 4);
				} else if (g_album.effect_id == 4) {
					LCD_Show_BMP_Thumbnail(0, 0, g_album.current_file, 2);
				} else {
					Effect_Apply(g_album.effect_id);
					LCD_Show_BMP(0, 0, g_album.current_file);
				}
				g_album.current_mode = MODE_VIEWER;
				printf("OK {\"dir\":\"%s\",\"file\":\"%s\"}\r\n", cmd, fname);
			}
		}
		else if (strcmp(cmd, "查看") == 0 && arg) {
			uint8_t i;
			snprintf(g_album.current_file, sizeof(g_album.current_file), "0:%s", arg);
			/* sync browser cursor to match viewed file */
			for (i = 0; i < Browser_GetCount(); i++) {
				Browser_GoTo(i);
				if (strcmp(Browser_GetSelected(), arg) == 0) break;
			}
			g_album.file_index = Browser_GetSelectedIndex();
			g_album.file_count = Browser_GetCount();
			g_album.current_mode = MODE_VIEWER;
			g_album.effect_id = 0;
			Effect_Apply(0);
			ILI9341_GramScan(6);
			ILI9341_Clear(0, 0, 240, 320);
			LCD_Show_BMP(0, 0, g_album.current_file);
			printf("OK {\"file\":\"%s\"}\r\n", arg);
		}
		else if (strcmp(cmd, "信息") == 0) {
			cmd_info(arg ? arg : g_album.current_file);
		}
		else if (strcmp(cmd, "特效") == 0 && arg) {
			if (strcmp(arg, "原图") == 0) g_album.effect_id = 0;
			else if (strcmp(arg, "灰度") == 0) g_album.effect_id = 1;
			else if (strcmp(arg, "反色") == 0) g_album.effect_id = 2;
			else if (strcmp(arg, "马赛克") == 0) g_album.effect_id = 3;
			else if (strcmp(arg, "缩略图") == 0) g_album.effect_id = 4;
			else { printf("错误 未知特效\r\n"); return; }
			printf("OK {\"effect\":\"%s\"}\r\n", arg);
				if (g_album.current_mode == MODE_VIEWER && g_album.current_file[0]) {
					ILI9341_GramScan(6);
					core_redraw_viewer();
				}
				else if (g_album.current_mode == MODE_ZOOM_PAN && g_album.current_file[0]) {
					if (g_album.effect_id == 3 || g_album.effect_id == 4) {
						g_album.current_mode = MODE_VIEWER;
						g_album.zoom = 1.0f;
						g_album.pan_x = 0;
						g_album.pan_y = 0;
						ILI9341_GramScan(6);
						core_redraw_viewer();
					} else {
						core_redraw_zoom_pan();
					}
				}
			}
			else if (strcmp(cmd, "缩放") == 0 && arg) {
				z = atof(arg);
				if (z < 0.1f || z > 4.0f) { printf("错误 缩放范围0.25-4.0\r\n"); return; }
				g_album.zoom = z;
				if (g_album.current_file[0]) {
					FRESULT res;
					BITMAPFILEHEADER bitHead;
					BITMAPINFOHEADER bitInfoHead;
					WORD fileType;
					unsigned int read_num;
					int img_w, img_h;
					float vw, vh;
					res = f_open(&bmpfsrc, g_album.current_file, FA_OPEN_EXISTING | FA_READ);
					if (res == FR_OK) {
						f_read(&bmpfsrc, &fileType, sizeof(WORD), &read_num);
						if (fileType == 0x4d42) {
							f_read(&bmpfsrc, &bitHead, sizeof(tagBITMAPFILEHEADER), &read_num);
							f_read(&bmpfsrc, &bitInfoHead, sizeof(BITMAPINFOHEADER), &read_num);
							img_w = bitInfoHead.biWidth;
							img_h = bitInfoHead.biHeight;
							vw = 240.0f / g_album.zoom;
							vh = 320.0f / g_album.zoom;
							g_album.pan_x = (int16_t)(((float)img_w - vw) / 2.0f);
							g_album.pan_y = (int16_t)(((float)img_h - vh) / 2.0f);
						}
						f_close(&bmpfsrc);
					}
					if (g_album.current_mode != MODE_ZOOM_PAN) {
						g_album.prev_mode = g_album.current_mode;
						g_album.current_mode = MODE_ZOOM_PAN;
						g_album.zoom_pan_dir = 0;
					}
					core_redraw_zoom_pan();
				}
				printf("OK {\"zoom\":%.2f}\r\n", z);
			}
			else if (strcmp(cmd, "幻灯片") == 0) {
			if (arg && strcmp(arg, "关") == 0) {
				g_album.slideshow_active = 0;
				g_album.current_mode = MODE_BROWSER;
				printf("幻灯片已停止\r\n");
			} else {
				interval = 3;
				if (arg) {
					if (arg[0] >= '0' && arg[0] <= '9')
						interval = atoi(arg);
					else {
						/* arg is "on", check for second arg as interval */
						sp = strchr(arg, ' ');
						if (sp) {
							while (*sp == ' ') sp++;
							if (sp[0] >= '0' && sp[0] <= '9')
								interval = atoi(sp);
						}
					}
				}
				if (interval < 1) interval = 1;
				if (interval > 30) interval = 30;
				g_album.slideshow_interval_s = interval;
				g_album.slideshow_active = 1;
				g_album.current_mode = MODE_SLIDESHOW;
				g_album.file_index = Browser_GetSelectedIndex();
				g_album.file_count = Browser_GetCount();
				/* show first image immediately */
				{
					const char *fn = Browser_GetSelected();
					if (fn) {
						snprintf(g_album.current_file, sizeof(g_album.current_file), "0:%s", fn);
						ILI9341_GramScan(6);
						ILI9341_Clear(0, 0, 240, 320);
						LCD_Show_BMP(0, 0, g_album.current_file);
					}
				}
				printf("OK {\"slideshow\":\"on\",\"interval_s\":%d}\r\n", interval);
			}
		}
		else if (strcmp(cmd, "截屏") == 0 && arg) {
			LED_BLUE;
			printf("截屏中...\r\n");
			ILI9341_GramScan(6);
			snprintf(path, sizeof(path), "0:%s", arg);
			if (Screen_Shot(0, 0, LCD_X_LENGTH, LCD_Y_LENGTH, path) == 0) {
				LED_GREEN;
				printf("截屏已保存\r\n");
			} else {
				LED_RED;
				printf("错误 截屏失败\r\n");
			}
		}
		else if (strcmp(cmd, "删除") == 0 && arg) {
			snprintf(path, sizeof(path), "0:%s", arg);
			r = f_unlink(path);
			if (r == FR_OK) {
				printf("已删除\r\n");
				Browser_Refresh();
			} else {
				printf("错误 删除失败(错误码=%d)\r\n", r);
			}
		}
		else if (strcmp(cmd, "过渡") == 0 && arg) {
			if (strcmp(arg, "原图") == 0) g_album.trans_id = TRANS_NONE;
			else if (strcmp(arg, "右擦") == 0) g_album.trans_id = TRANS_WIPE_RIGHT;
			else if (strcmp(arg, "左擦") == 0) g_album.trans_id = TRANS_WIPE_LEFT;
			else if (strcmp(arg, "上擦") == 0) g_album.trans_id = TRANS_WIPE_UP;
			else if (strcmp(arg, "下擦") == 0) g_album.trans_id = TRANS_WIPE_DOWN;
			else if (strcmp(arg, "百叶窗") == 0) g_album.trans_id = TRANS_FADE;
			else { printf("错误 未知过渡\r\n"); return; }
			printf("OK {\"transition\":\"%s\"}\r\n", arg);
		}
		else if (strcmp(cmd, "镜像") == 0) {
			uint8_t scale;
			uint16_t out_w, out_h;
			uint32_t pixel_count;
			uint8_t len_buf[4];
			uint16_t x, y;
			uint16_t sx, sy;

			scale = arg ? atoi(arg) : 1;
			if (scale < 1) scale = 1;
			if (scale > 4) scale = 4;

			out_w = 240 / scale;
			out_h = 320 / scale;
			pixel_count = (uint32_t)out_w * out_h;

			printf("镜像 %d %d\r\n", out_w, out_h);

			/* binary frame header */
			USART_SendData(USART1, 0xAA);
			while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
			USART_SendData(USART1, 0x55);
			while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);

			/* 4-byte length, big-endian */
			len_buf[0] = (uint8_t)((pixel_count * 2) >> 24);
			len_buf[1] = (uint8_t)((pixel_count * 2) >> 16);
			len_buf[2] = (uint8_t)((pixel_count * 2) >> 8);
			len_buf[3] = (uint8_t)(pixel_count * 2);
			USART_SendBuffer(len_buf, 4);

			/* point-read each pixel via proven GetPointPixel */
			ILI9341_GramScan(6);
			for (y = 0; y < out_h; y++) {
				sy = y * scale;
				for (x = 0; x < out_w; x++) {
					sx = x * scale;
					mirror_send_rgb565(ILI9341_GetPointPixel(sx, sy));
				}
			}

			/* binary frame footer */
			USART_SendData(USART1, 0x55);
			while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
			USART_SendData(USART1, 0xAA);
			while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);

			printf("\r\nOK MIRROR_END\r\n");
		}
		else if (strcmp(cmd, "涂鸦") == 0) {
			if (arg && (strcmp(arg, "关") == 0 || strcmp(arg, "保存") == 0)) {
				core_graffiti_cmd("涂鸦", "关");
			} else {
				if (!g_album.current_file[0]) {
					printf("错误 未加载文件\r\n");
				} else {
					core_enter_graffiti();
				}
			}
		}
		else if (strcmp(cmd, "画笔") == 0 || strcmp(cmd, "移动") == 0) {
			core_graffiti_cmd(cmd, arg);
		}
		else {
			printf("错误 未知命令 输入帮助\r\n");
		}
	}
}
