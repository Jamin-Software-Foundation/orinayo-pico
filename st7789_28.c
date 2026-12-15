/*
 * ST7789V driver for the Pimoroni Pico Display Pack 2.8".
 *
 * Copyright 2026
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "st7789_28.h"

#include <stddef.h>
#include <string.h>

#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "pico/stdlib.h"

enum {
    LCD_CS_PIN = 17,
    LCD_DC_PIN = 16,
    LCD_SCK_PIN = 18,
    LCD_MOSI_PIN = 19,
    LCD_BACKLIGHT_PIN = 20,
    LCD_SPI_BAUDRATE = 40000000,
};

enum {
    ST7789_SWRESET = 0x01,
    ST7789_SLPOUT = 0x11,
    ST7789_INVON = 0x21,
    ST7789_DISPON = 0x29,
    ST7789_CASET = 0x2A,
    ST7789_RASET = 0x2B,
    ST7789_RAMWR = 0x2C,
    ST7789_TEON = 0x35,
    ST7789_MADCTL = 0x36,
    ST7789_COLMOD = 0x3A,
    ST7789_RAMCTRL = 0xB0,
};

static const uint8_t font_5x7[59][5] = {
    ['!' - ' '] = {0x00, 0x00, 0x5F, 0x00, 0x00},
    ['-' - ' '] = {0x08, 0x08, 0x08, 0x08, 0x08},
    ['.' - ' '] = {0x00, 0x60, 0x60, 0x00, 0x00},
    ['0' - ' '] = {0x3E, 0x51, 0x49, 0x45, 0x3E},
    ['1' - ' '] = {0x00, 0x42, 0x7F, 0x40, 0x00},
    ['2' - ' '] = {0x42, 0x61, 0x51, 0x49, 0x46},
    ['3' - ' '] = {0x21, 0x41, 0x45, 0x4B, 0x31},
    ['4' - ' '] = {0x18, 0x14, 0x12, 0x7F, 0x10},
    ['5' - ' '] = {0x27, 0x45, 0x45, 0x45, 0x39},
    ['6' - ' '] = {0x3C, 0x4A, 0x49, 0x49, 0x30},
    ['7' - ' '] = {0x01, 0x71, 0x09, 0x05, 0x03},
    ['8' - ' '] = {0x36, 0x49, 0x49, 0x49, 0x36},
    ['9' - ' '] = {0x06, 0x49, 0x49, 0x29, 0x1E},
    [':' - ' '] = {0x00, 0x36, 0x36, 0x00, 0x00},
    ['A' - ' '] = {0x7E, 0x11, 0x11, 0x11, 0x7E},
    ['B' - ' '] = {0x7F, 0x49, 0x49, 0x49, 0x36},
    ['C' - ' '] = {0x3E, 0x41, 0x41, 0x41, 0x22},
    ['D' - ' '] = {0x7F, 0x41, 0x41, 0x22, 0x1C},
    ['E' - ' '] = {0x7F, 0x49, 0x49, 0x49, 0x41},
    ['F' - ' '] = {0x7F, 0x09, 0x09, 0x09, 0x01},
    ['G' - ' '] = {0x3E, 0x41, 0x49, 0x49, 0x7A},
    ['H' - ' '] = {0x7F, 0x08, 0x08, 0x08, 0x7F},
    ['I' - ' '] = {0x00, 0x41, 0x7F, 0x41, 0x00},
    ['J' - ' '] = {0x20, 0x40, 0x41, 0x3F, 0x01},
    ['K' - ' '] = {0x7F, 0x08, 0x14, 0x22, 0x41},
    ['L' - ' '] = {0x7F, 0x40, 0x40, 0x40, 0x40},
    ['M' - ' '] = {0x7F, 0x02, 0x0C, 0x02, 0x7F},
    ['N' - ' '] = {0x7F, 0x04, 0x08, 0x10, 0x7F},
    ['O' - ' '] = {0x3E, 0x41, 0x41, 0x41, 0x3E},
    ['P' - ' '] = {0x7F, 0x09, 0x09, 0x09, 0x06},
    ['Q' - ' '] = {0x3E, 0x41, 0x51, 0x21, 0x5E},
    ['R' - ' '] = {0x7F, 0x09, 0x19, 0x29, 0x46},
    ['S' - ' '] = {0x46, 0x49, 0x49, 0x49, 0x31},
    ['T' - ' '] = {0x01, 0x01, 0x7F, 0x01, 0x01},
    ['U' - ' '] = {0x3F, 0x40, 0x40, 0x40, 0x3F},
    ['V' - ' '] = {0x1F, 0x20, 0x40, 0x20, 0x1F},
    ['W' - ' '] = {0x3F, 0x40, 0x38, 0x40, 0x3F},
    ['X' - ' '] = {0x63, 0x14, 0x08, 0x14, 0x63},
    ['Y' - ' '] = {0x07, 0x08, 0x70, 0x08, 0x07},
    ['Z' - ' '] = {0x61, 0x51, 0x49, 0x45, 0x43},
};

static void write_command(uint8_t command, const uint8_t *data, size_t length) {
    gpio_put(LCD_CS_PIN, 0);
    gpio_put(LCD_DC_PIN, 0);
    spi_write_blocking(spi0, &command, 1);
    if (length > 0) {
        gpio_put(LCD_DC_PIN, 1);
        spi_write_blocking(spi0, data, length);
    }
    gpio_put(LCD_CS_PIN, 1);
}

static void set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    uint8_t range[4];

    range[0] = (uint8_t)(x0 >> 8);
    range[1] = (uint8_t)x0;
    range[2] = (uint8_t)(x1 >> 8);
    range[3] = (uint8_t)x1;
    write_command(ST7789_CASET, range, sizeof(range));

    range[0] = (uint8_t)(y0 >> 8);
    range[1] = (uint8_t)y0;
    range[2] = (uint8_t)(y1 >> 8);
    range[3] = (uint8_t)y1;
    write_command(ST7789_RASET, range, sizeof(range));
}

static void begin_pixel_write(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    uint8_t command = ST7789_RAMWR;
    set_window(x0, y0, x1, y1);
    gpio_put(LCD_CS_PIN, 0);
    gpio_put(LCD_DC_PIN, 0);
    spi_write_blocking(spi0, &command, 1);
    gpio_put(LCD_DC_PIN, 1);
}

static void write_color_pixels(uint16_t color, uint32_t count) {
    uint8_t buffer[128];
    for (size_t i = 0; i < sizeof(buffer); i += 2) {
        buffer[i] = (uint8_t)(color >> 8);
        buffer[i + 1] = (uint8_t)color;
    }

    gpio_put(LCD_CS_PIN, 0);
    gpio_put(LCD_DC_PIN, 1);
    while (count > 0) {
        uint32_t pixels = count > sizeof(buffer) / 2 ? sizeof(buffer) / 2 : count;
        spi_write_blocking(spi0, buffer, pixels * 2);
        count -= pixels;
    }
    gpio_put(LCD_CS_PIN, 1);
}

void st7789_28_init(void) {
    spi_init(spi0, LCD_SPI_BAUDRATE);
    gpio_set_function(LCD_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(LCD_MOSI_PIN, GPIO_FUNC_SPI);

    gpio_init(LCD_CS_PIN);
    gpio_init(LCD_DC_PIN);
    gpio_init(LCD_BACKLIGHT_PIN);
    gpio_set_dir(LCD_CS_PIN, GPIO_OUT);
    gpio_set_dir(LCD_DC_PIN, GPIO_OUT);
    gpio_set_dir(LCD_BACKLIGHT_PIN, GPIO_OUT);
    gpio_put(LCD_CS_PIN, 1);
    gpio_put(LCD_DC_PIN, 1);
    gpio_put(LCD_BACKLIGHT_PIN, 0);

    write_command(ST7789_SWRESET, NULL, 0);
    sleep_ms(150);

    const uint8_t pixel_format = 0x05;
    const uint8_t memory_access = 0x70;
    const uint8_t ram_control[] = {0x00, 0xC0};
    write_command(ST7789_TEON, NULL, 0);
    write_command(ST7789_COLMOD, &pixel_format, 1);

    const uint8_t porch[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};
    const uint8_t gate = 0x35;
    const uint8_t vcom = 0x1F;
    const uint8_t lcm = 0x2C;
    const uint8_t vdv_vrh = 0x01;
    const uint8_t vrhs = 0x12;
    const uint8_t vdvs = 0x20;
    const uint8_t frame_rate = 0x0F;
    const uint8_t power[] = {0xA4, 0xA1};
    const uint8_t gamma_positive[] = {0xD0, 0x08, 0x11, 0x08, 0x0C, 0x15, 0x39, 0x33,
                                      0x50, 0x36, 0x13, 0x14, 0x29, 0x2D};
    const uint8_t gamma_negative[] = {0xD0, 0x08, 0x10, 0x08, 0x06, 0x06, 0x39, 0x44,
                                      0x51, 0x0B, 0x16, 0x14, 0x2F, 0x31};
    write_command(0xB2, porch, sizeof(porch));
    write_command(0xB7, &gate, 1);
    write_command(0xBB, &vcom, 1);
    write_command(0xC0, &lcm, 1);
    write_command(0xC2, &vdv_vrh, 1);
    write_command(0xC3, &vrhs, 1);
    write_command(0xC4, &vdvs, 1);
    write_command(0xC6, &frame_rate, 1);
    write_command(0xD0, power, sizeof(power));
    write_command(ST7789_RAMCTRL, ram_control, sizeof(ram_control));
    write_command(0xE0, gamma_positive, sizeof(gamma_positive));
    write_command(0xE1, gamma_negative, sizeof(gamma_negative));
    write_command(ST7789_INVON, NULL, 0);
    write_command(ST7789_SLPOUT, NULL, 0);
    sleep_ms(120);
    write_command(ST7789_DISPON, NULL, 0);
    sleep_ms(100);
    write_command(ST7789_MADCTL, &memory_access, 1);
    gpio_put(LCD_BACKLIGHT_PIN, 1);
}

void st7789_28_fill_rect(int16_t x, int16_t y, int16_t width, int16_t height, uint16_t color) {
    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x0 + width;
    int32_t y1 = y0 + height;
    if (width <= 0 || height <= 0 || x1 <= 0 || y1 <= 0 ||
        x0 >= ST7789_28_WIDTH || y0 >= ST7789_28_HEIGHT)
        return;

    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > ST7789_28_WIDTH)
        x1 = ST7789_28_WIDTH;
    if (y1 > ST7789_28_HEIGHT)
        y1 = ST7789_28_HEIGHT;

    begin_pixel_write((uint16_t)x0, (uint16_t)y0, (uint16_t)(x1 - 1), (uint16_t)(y1 - 1));
    write_color_pixels(color, (uint32_t)(x1 - x0) * (uint32_t)(y1 - y0));
}

void st7789_28_fill(uint16_t color) {
    st7789_28_fill_rect(0, 0, ST7789_28_WIDTH, ST7789_28_HEIGHT, color);
}

void st7789_28_draw_text(int16_t x, int16_t y, const char *text, uint16_t foreground,
                         uint16_t background, uint8_t scale) {
    if (text == NULL || scale == 0)
        return;

    size_t length = strlen(text);
    int32_t text_width = (int32_t)length * 6 * scale;
    int32_t x0 = x < 0 ? 0 : x;
    int32_t y0 = y < 0 ? 0 : y;
    int32_t x1 = x + text_width;
    int32_t y1 = y + 8 * scale;
    if (x1 > ST7789_28_WIDTH)
        x1 = ST7789_28_WIDTH;
    if (y1 > ST7789_28_HEIGHT)
        y1 = ST7789_28_HEIGHT;
    if (x0 >= x1 || y0 >= y1)
        return;

    begin_pixel_write((uint16_t)x0, (uint16_t)y0, (uint16_t)(x1 - 1), (uint16_t)(y1 - 1));
    uint8_t row[ST7789_28_WIDTH * 2];
    for (int32_t py = y0; py < y1; py++) {
        int32_t glyph_y = (py - y) / scale;
        size_t index = 0;
        for (int32_t px = x0; px < x1; px++) {
            int32_t text_x = px - x;
            size_t character = (size_t)(text_x / (6 * scale));
            unsigned char code = (unsigned char)text[character];
            const uint8_t *glyph = code >= ' ' && code <= 'Z' ? font_5x7[code - ' '] : NULL;
            int32_t glyph_x = (text_x / scale) % 6;
            uint16_t color = background;
            if (glyph != NULL && glyph_x < 5 && glyph_y >= 0 && glyph_y < 7 &&
                (glyph[glyph_x] & (1u << glyph_y)))
                color = foreground;
            row[index++] = (uint8_t)(color >> 8);
            row[index++] = (uint8_t)color;
        }
        spi_write_blocking(spi0, row, (x1 - x0) * 2);
    }
    gpio_put(LCD_CS_PIN, 1);
}
