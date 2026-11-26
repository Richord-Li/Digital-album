#include "album_key.h"
#include "../key/bsp_key.h"
#include <stdio.h>

#define DEBOUNCE_TICKS   3     /* consecutive same reads to confirm */
#define LONG_TICKS       800   /* ~800ms hold = long press */

static uint8_t  g_k1_state;    /* 0=idle, 1=debounce, 2=pressed */
static uint8_t  g_k2_state;
static uint8_t  g_k1_debounce;
static uint8_t  g_k2_debounce;
static uint32_t g_k1_timer;
static uint32_t g_k2_timer;
static uint8_t  g_k1_long_fired;
static uint8_t  g_k2_long_fired;

static KeyEvent g_event_queue[8];
static volatile uint8_t g_event_head;
static volatile uint8_t g_event_tail;
static volatile uint32_t g_sys_ticks;
volatile uint32_t g_key_event_count;

static void push_event(KeyEvent ev)
{
	uint8_t next = (g_event_tail + 1) % 8;
	if (next != g_event_head) {
		g_event_queue[g_event_tail] = ev;
		g_event_tail = next;
		g_key_event_count++;
	}
}

void AlbumKey_Init(void)
{
	g_k1_state = 0;
	g_k2_state = 0;
	g_k1_debounce = 0;
	g_k2_debounce = 0;
	g_k1_timer = 0;
	g_k2_timer = 0;
	g_k1_long_fired = 0;
	g_k2_long_fired = 0;
	g_event_head = 0;
	g_event_tail = 0;
	g_key_event_count = 0;
}

/* called from SysTick ISR: just count ticks */
void AlbumKey_Tick(void)
{
	g_sys_ticks++;
}

/* called from main loop: poll GPIO and generate key events */
void AlbumKey_Poll(void)
{
	uint8_t k1_raw;
	uint8_t k2_raw;
	uint32_t now;

	now = g_sys_ticks;

	/* read raw GPIO */
	k1_raw = (GPIO_ReadInputDataBit(KEY1_GPIO_PORT, KEY1_GPIO_PIN) == KEY_ON) ? 1 : 0;
	k2_raw = (GPIO_ReadInputDataBit(KEY2_GPIO_PORT, KEY2_GPIO_PIN) == KEY_ON) ? 1 : 0;

	/* === KEY1 === */
	switch (g_k1_state) {
	case 0: /* idle */
		if (k1_raw) {
			g_k1_state = 1;
			g_k1_debounce = 1;
		}
		break;
	case 1: /* debouncing */
		if (k1_raw) {
			g_k1_debounce++;
			if (g_k1_debounce >= DEBOUNCE_TICKS) {
				g_k1_state = 2;
				g_k1_timer = now;
				g_k1_long_fired = 0;
			}
		} else {
			g_k1_state = 0;
		}
		break;
	case 2: /* pressed */
		if (!k1_raw) {
			/* released */
			if (!g_k1_long_fired) {
				push_event(KEY1_SHORT);
				printf("[POLL] K1_SHORT (hold=%lums)\r\n", now - g_k1_timer);
			}
			g_k1_state = 0;
		} else if (!g_k1_long_fired && (now - g_k1_timer) >= LONG_TICKS) {
			g_k1_long_fired = 1;
			push_event(KEY1_LONG);
			printf("[POLL] K1_LONG\r\n");
		}
		break;
	}

	/* === KEY2 === */
	switch (g_k2_state) {
	case 0:
		if (k2_raw) {
			g_k2_state = 1;
			g_k2_debounce = 1;
		}
		break;
	case 1:
		if (k2_raw) {
			g_k2_debounce++;
			if (g_k2_debounce >= DEBOUNCE_TICKS) {
				g_k2_state = 2;
				g_k2_timer = now;
				g_k2_long_fired = 0;
			}
		} else {
			g_k2_state = 0;
		}
		break;
	case 2:
		if (!k2_raw) {
			if (!g_k2_long_fired) {
				push_event(KEY2_SHORT);
				printf("[POLL] K2_SHORT (hold=%lums)\r\n", now - g_k2_timer);
			}
			g_k2_state = 0;
		} else if (!g_k2_long_fired && (now - g_k2_timer) >= LONG_TICKS) {
			g_k2_long_fired = 1;
			push_event(KEY2_LONG);
			printf("[POLL] K2_LONG\r\n");
		}
		break;
	}
}

KeyEvent AlbumKey_GetEvent(void)
{
	KeyEvent ev;
	if (g_event_head == g_event_tail)
		return KEY_NONE;
	ev = g_event_queue[g_event_head];
	g_event_head = (g_event_head + 1) % 8;
	return ev;
}

void AlbumKey_Flush(void)
{
	g_event_head = 0;
	g_event_tail = 0;
	g_k1_state = 0;
	g_k2_state = 0;
	g_k1_debounce = 0;
	g_k2_debounce = 0;
	g_k1_long_fired = 0;
	g_k2_long_fired = 0;
}

uint32_t AlbumKey_GetTicks(void)
{
	return g_sys_ticks;
}
