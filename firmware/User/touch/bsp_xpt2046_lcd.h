#ifndef __BSP_XPT2046_LCD_H
#define __BSP_XPT2046_LCD_H

#include "stm32f10x.h"

/* ---- pin definitions (software SPI) ---- */
/* PENIRQ: PE4 (active low when touched) */
#define TOUCH_PENIRQ_CLK  RCC_APB2Periph_GPIOE
#define TOUCH_PENIRQ_PORT GPIOE
#define TOUCH_PENIRQ_PIN  GPIO_Pin_4

/* SCK: PE0 */
#define TOUCH_SCK_CLK     RCC_APB2Periph_GPIOE
#define TOUCH_SCK_PORT    GPIOE
#define TOUCH_SCK_PIN     GPIO_Pin_0

/* CS: PD13 */
#define TOUCH_CS_CLK      RCC_APB2Periph_GPIOD
#define TOUCH_CS_PORT     GPIOD
#define TOUCH_CS_PIN      GPIO_Pin_13

/* MOSI: PE2 */
#define TOUCH_MOSI_CLK    RCC_APB2Periph_GPIOE
#define TOUCH_MOSI_PORT   GPIOE
#define TOUCH_MOSI_PIN    GPIO_Pin_2

/* MISO: PE3 */
#define TOUCH_MISO_CLK    RCC_APB2Periph_GPIOE
#define TOUCH_MISO_PORT   GPIOE
#define TOUCH_MISO_PIN    GPIO_Pin_3

/* ---- calibration (raw ADC -> screen pixel) ---- */
#define TOUCH_X_MIN      110
#define TOUCH_X_MAX      1860
#define TOUCH_Y_MIN      120
#define TOUCH_Y_MAX      1900

/* ---- gesture threshold (pixels) ---- */
#define TOUCH_SWIPE_THRESHOLD  30

void XPT2046_Init(void);
void XPT2046_TouchEvenHandler(void);

/* application callbacks — override in main application */
void XPT2046_TouchDown(uint16_t x, uint16_t y);
void XPT2046_TouchUp(uint16_t x, uint16_t y);

#endif
