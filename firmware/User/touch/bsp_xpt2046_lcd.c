/**
  * XPT2046 resistive touch-screen driver (software SPI).
  *
  * Pin mapping (per 野火 指南者 official schematic):
  *   SCK  = PE0   MOSI = PE2   MISO = PE3
  *   CS   = PD13  PENIRQ = PE4 (active low)
  *
  * Tick-based debounce (30ms) with 3-state machine.
  * Blue LED (PB1) lights while touch is held.
  * ADC polling at ~100Hz via SPI as primary detection;
  * PENIRQ used as fast-path supplement.
  */

#include "bsp_xpt2046_lcd.h"
#include "../album/album_key.h"
#include "../led/bsp_led.h"
#include <stdio.h>

/* debounce state machine */
typedef enum {
    TOUCH_STATE_RELEASE,
    TOUCH_STATE_WAITING,
    TOUCH_STATE_PRESSED
} TouchState;

static TouchState g_touch_state = TOUCH_STATE_RELEASE;
static uint32_t  g_touch_state_tick = 0;
static uint16_t  g_touch_adc_x = 0;
static uint16_t  g_touch_adc_y = 0;

/* saved coords for quick-tap release */
static uint16_t  g_save_x = 0;
static uint16_t  g_save_y = 0;
static uint8_t   g_save_ok = 0;

/* ADC polling timer */
static uint32_t  g_last_poll_tick = 0;

#define POLL_INTERVAL_MS  10
#define DEBOUNCE_MS       30

/* ---- weak callbacks (override in application) ---- */
__weak void XPT2046_TouchDown(uint16_t x, uint16_t y)
{
    (void)x; (void)y;
}

__weak void XPT2046_TouchUp(uint16_t x, uint16_t y)
{
    (void)x; (void)y;
}

/* ---- SPI helpers (bit-bang, ~200kHz) ---- */

static void spi_delay(void)
{
    volatile uint16_t i;
    for (i = 0; i < 36; i++) { __nop(); }   /* ~5us @72MHz */
}

/* CS low = chip selected (active) */
static void cs_select(void)
{
    GPIO_ResetBits(TOUCH_CS_PORT, TOUCH_CS_PIN);
}

/* CS high = chip deselected */
static void cs_deselect(void)
{
    GPIO_SetBits(TOUCH_CS_PORT, TOUCH_CS_PIN);
}

static void spi_write_byte(uint8_t dat)
{
    uint8_t i;
    for (i = 0; i < 8; i++) {
        GPIO_ResetBits(TOUCH_SCK_PORT, TOUCH_SCK_PIN);
        if (dat & 0x80)
            GPIO_SetBits(TOUCH_MOSI_PORT, TOUCH_MOSI_PIN);
        else
            GPIO_ResetBits(TOUCH_MOSI_PORT, TOUCH_MOSI_PIN);
        dat <<= 1;
        spi_delay();
        GPIO_SetBits(TOUCH_SCK_PORT, TOUCH_SCK_PIN);
        spi_delay();
    }
}

static uint16_t spi_read_word(void)
{
    uint8_t i;
    uint16_t val;

    val = 0;
    for (i = 0; i < 16; i++) {
        GPIO_ResetBits(TOUCH_SCK_PORT, TOUCH_SCK_PIN);
        spi_delay();
        GPIO_SetBits(TOUCH_SCK_PORT, TOUCH_SCK_PIN);
        val <<= 1;
        if (GPIO_ReadInputDataBit(TOUCH_MISO_PORT, TOUCH_MISO_PIN) != Bit_RESET)
            val |= 1;
        spi_delay();
    }
    return val;
}

/*
 * Read ADC for a given channel.
 * 0x90 = X position (measures Y+), 0xD0 = Y position (measures X+)
 */
static uint16_t read_adc(uint8_t cmd)
{
    uint16_t val;
    cs_select();
    spi_write_byte(cmd);
    val = spi_read_word();
    cs_deselect();
    return val >> 4;   /* 12-bit result in upper bits */
}

/*
 * Poll XPT2046 ADC via SPI.
 * Returns 1 if both X and Y ADC values exceed threshold.
 * Fills *px, *py with LCD-mapped coordinates.
 */
static uint8_t read_touch_point(uint16_t *px, uint16_t *py)
{
    uint16_t adc_x, adc_y;
    int32_t sx, sy;
    uint8_t ok;

    ok = 0;
    /* Read each channel twice in a row: first discarded, second used.
       XPT2046 needs settling after switching channels (X<->Y). */
    read_adc(0x90);
    adc_x = read_adc(0x90);
    read_adc(0xD0);
    adc_y = read_adc(0xD0);

    if (adc_x > 50 && adc_y > 50) {
        g_touch_adc_x = adc_x;
        g_touch_adc_y = adc_y;

        /* Touch panel rotated 90 deg vs LCD:
           adc_y -> LCD X,  adc_x -> LCD Y (inverted) */
        sx = (int32_t)(adc_y - TOUCH_Y_MIN) * 240 / (TOUCH_Y_MAX - TOUCH_Y_MIN);
        sy = (int32_t)(adc_x - TOUCH_X_MIN) * 320 / (TOUCH_X_MAX - TOUCH_X_MIN);

        if      (sx < 0)   sx = 0;
        if      (sx > 239) sx = 239;
        if      (sy < 0)   sy = 0;
        if      (sy > 319) sy = 319;

        *px = (uint16_t)sx;
        *py = (uint16_t)(319 - sy);
        ok = 1;
    }
    return ok;
}

/*
 * Touch detection: PENIRQ fast path + ADC polling fallback (10ms).
 * Returns: 0=nothing, 1=just pressed, 2=just released, 3=held
 */
static uint8_t touch_detect(void)
{
    uint8_t pen_down;
    uint32_t now;
    uint16_t dummy_x, dummy_y;

    now = AlbumKey_GetTicks();

    /* fast path: check PENIRQ (PE4, active low) */
    pen_down = (GPIO_ReadInputDataBit(TOUCH_PENIRQ_PORT, TOUCH_PENIRQ_PIN) == Bit_RESET)
               ? 1 : 0;

    /* poll ADC every POLL_INTERVAL_MS as supplement */
    if (!pen_down && (now - g_last_poll_tick >= POLL_INTERVAL_MS)) {
        g_last_poll_tick = now;
        if (read_touch_point(&dummy_x, &dummy_y)) {
            pen_down = 1;
        }
    }

    /* also poll if pen_down is set (verify via ADC for debounce accuracy) */
    if (pen_down && (now - g_last_poll_tick >= POLL_INTERVAL_MS)) {
        g_last_poll_tick = now;
        if (!read_touch_point(&dummy_x, &dummy_y)) {
            pen_down = 0;
        }
    }

    switch (g_touch_state) {
    case TOUCH_STATE_RELEASE:
        if (pen_down) {
            g_touch_state = TOUCH_STATE_WAITING;
            g_touch_state_tick = now;
        }
        return 0;

    case TOUCH_STATE_WAITING:
        if (!pen_down) {
            g_touch_state = TOUCH_STATE_RELEASE;
            return 0;
        }
        if (now - g_touch_state_tick >= DEBOUNCE_MS) {
            g_touch_state = TOUCH_STATE_PRESSED;
            g_touch_state_tick = now;
            return 1;   /* just pressed */
        }
        return 0;

    case TOUCH_STATE_PRESSED:
        if (!pen_down) {
            g_touch_state = TOUCH_STATE_RELEASE;
            return 2;   /* just released */
        }
        return 3;       /* held */

    default:
        g_touch_state = TOUCH_STATE_RELEASE;
        return 0;
    }
}

/* ---- main handler (called every main loop iteration) ---- */

void XPT2046_TouchEvenHandler(void)
{
    uint8_t ev;
    uint16_t x, y;
    uint8_t valid;

    ev = touch_detect();

    if (ev == 1) {
        /* just pressed */
        LED_BLUE;
        valid = read_touch_point(&x, &y);
        if (valid) {
            g_save_x = x;
            g_save_y = y;
            g_save_ok = 1;
            printf("[TOUCH] DOWN raw=%u,%u lcd=%u,%u\r\n",
                   g_touch_adc_x, g_touch_adc_y, x, y);
            XPT2046_TouchDown(x, y);
        } else {
            printf("[TOUCH] DOWN adc_read_failed\r\n");
        }
    } else if (ev == 2) {
        /* just released */
        LED_RGBOFF;
        if (g_save_ok) {
            XPT2046_TouchUp(g_save_x, g_save_y);
            g_save_ok = 0;
        }
    } else if (ev == 3) {
        /* held — for graffiti continuous drawing */
        valid = read_touch_point(&x, &y);
        if (valid) {
            g_save_x = x;
            g_save_y = y;
            g_save_ok = 1;
            XPT2046_TouchDown(x, y);
        }
    }
}

/* ---- init ---- */

void XPT2046_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* enable GPIOE (SCK/MOSI/MISO/PENIRQ) and GPIOD (CS) clocks */
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOE | RCC_APB2Periph_GPIOD, ENABLE);

    /* SCK=PE0, MOSI=PE2 = push-pull outputs */
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;

    GPIO_InitStructure.GPIO_Pin = TOUCH_SCK_PIN;
    GPIO_Init(TOUCH_SCK_PORT, &GPIO_InitStructure);
    GPIO_InitStructure.GPIO_Pin = TOUCH_MOSI_PIN;
    GPIO_Init(TOUCH_MOSI_PORT, &GPIO_InitStructure);

    /* CS=PD13 = push-pull output */
    GPIO_InitStructure.GPIO_Pin = TOUCH_CS_PIN;
    GPIO_Init(TOUCH_CS_PORT, &GPIO_InitStructure);

    /* MISO=PE3 = floating input */
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_InitStructure.GPIO_Pin  = TOUCH_MISO_PIN;
    GPIO_Init(TOUCH_MISO_PORT, &GPIO_InitStructure);

    /* PENIRQ=PE4 = floating input */
    GPIO_InitStructure.GPIO_Pin  = TOUCH_PENIRQ_PIN;
    GPIO_Init(TOUCH_PENIRQ_PORT, &GPIO_InitStructure);

    /* idle state: CS high (deselected), SCK high, MOSI low */
    cs_deselect();
    GPIO_SetBits(TOUCH_SCK_PORT, TOUCH_SCK_PIN);
    GPIO_ResetBits(TOUCH_MOSI_PORT, TOUCH_MOSI_PIN);

    g_touch_state = TOUCH_STATE_RELEASE;
    g_last_poll_tick = AlbumKey_GetTicks();

    printf("[TOUCH] init OK  SCK=PE0 MOSI=PE2 MISO=PE3 CS=PD13 PENIRQ=PE4\r\n");
}
