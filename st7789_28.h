/*
 * Copyright 2026
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#pragma once

#include <stdint.h>

#define ST7789_28_WIDTH 320
#define ST7789_28_HEIGHT 240

void st7789_28_init(void);
void st7789_28_fill(uint16_t color);
void st7789_28_fill_rect(int16_t x, int16_t y, int16_t width, int16_t height, uint16_t color);
void st7789_28_draw_text(int16_t x, int16_t y, const char *text, uint16_t foreground,
                         uint16_t background, uint8_t scale);
