/*
 * display.c
 *
 * Screen test pattern and UART text UI for the Pico MIDI Looper.
 *
 * Copyright 2025, Hiroyuki OYAMA
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <stdbool.h>
#include <stdio.h>

#include "ghost_note.h"
#include "looper.h"
#include "st7789_28.h"

enum {
    SCREEN_BACKGROUND = 0x0842,
    SCREEN_PANEL = 0x10A4,
    SCREEN_CYAN = 0x07FF,
    SCREEN_LIME = 0xBFE0,
    SCREEN_WHITE = 0xFFFF,
    SCREEN_YELLOW = 0xFFE0,
    SCREEN_PINK = 0xF81F,
    SCREEN_ORANGE = 0xFD20,
    SCREEN_GREEN = 0x07E0,
    SCREEN_BLUE = 0x041F,
    SCREEN_RED = 0xF800,
};

static const uint16_t demo_track_colors[] = {SCREEN_CYAN, SCREEN_LIME, SCREEN_PINK, SCREEN_YELLOW};
static const uint8_t demo_pattern[4][16] = {
    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0},
    {0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0},
    {1, 0, 0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0, 0, 1, 0},
    {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1},
};

static uint8_t demo_playhead;
static uint32_t demo_next_update_ms;

void display_init(void) {
    st7789_28_init();
    st7789_28_fill(SCREEN_BACKGROUND);
    st7789_28_fill_rect(0, 0, ST7789_28_WIDTH, 5, SCREEN_CYAN);
    st7789_28_draw_text(24, 21, "ORINAYO", SCREEN_WHITE, SCREEN_BACKGROUND, 3);
    st7789_28_draw_text(26, 54, "DISPLAY ONLINE", SCREEN_LIME, SCREEN_BACKGROUND, 2);
    st7789_28_draw_text(26, 79, "ST7789V 320X240", SCREEN_CYAN, SCREEN_BACKGROUND, 1);

    const uint16_t color_bar[] = {SCREEN_RED, SCREEN_ORANGE, SCREEN_YELLOW, SCREEN_GREEN,
                                  SCREEN_CYAN, SCREEN_BLUE, SCREEN_PINK};
    for (size_t i = 0; i < sizeof(color_bar) / sizeof(color_bar[0]); i++)
        st7789_28_fill_rect(26 + (int16_t)i * 39, 101, 34, 5, color_bar[i]);

    for (uint8_t track = 0; track < 4; track++) {
        for (uint8_t step = 0; step < 16; step++) {
            uint16_t color = demo_pattern[track][step] ? demo_track_colors[track] : SCREEN_PANEL;
            st7789_28_fill_rect(26 + (int16_t)step * 17, 119 + (int16_t)track * 22, 13, 16, color);
        }
    }
    st7789_28_draw_text(26, 216, "16 STEP SEQUENCER", SCREEN_WHITE, SCREEN_BACKGROUND, 1);

    demo_playhead = 0;
    demo_next_update_ms = to_ms_since_boot(get_absolute_time());
    st7789_28_fill_rect(24, 117, 2, 91, SCREEN_CYAN);
}

void display_demo_update(void) {
    uint32_t now = to_ms_since_boot(get_absolute_time());
    if ((int32_t)(now - demo_next_update_ms) < 0)
        return;

    st7789_28_fill_rect(24 + (int16_t)demo_playhead * 17, 117, 2, 91, SCREEN_BACKGROUND);
    demo_playhead = (demo_playhead + 1) % 16;
    st7789_28_fill_rect(24 + (int16_t)demo_playhead * 17, 117, 2, 91, SCREEN_CYAN);
    demo_next_update_ms = now + 125;
}

#define ANSI_BLACK "\x1b[30m"
#define ANSI_BRIGHT_BLACK "\x1b[90m"
#define ANSI_BRIGHT_BLUE "\x1b[94m"
#define ANSI_BRIGHT_MAGENTA "\x1b[95m"
#define ANSI_CALM_GREEN "\x1b[38;5;64m"
#define ANSI_SOFT_RED "\x1b[38;5;160m"
#define ANSI_BG_WHITE "\x1b[47m"
#define ANSI_BOLD "\x1b[1m"
#define ANSI_RESET "\x1b[0m"

#define ANSI_CLEAR_SCREEN "\x1b[2J"
#define ANSI_CURSOR_HOME "\x1b[H"
#define ANSI_CLEAR_HOME ANSI_CURSOR_HOME ANSI_CLEAR_SCREEN
#define ANSI_HIDE_CURSOR "\x1b[?25l"
#define ANSI_CURSOR_FMT "\x1b[%u;%uH"
#define ANSI_CLEAR_EOL "\x1b[K"

#define ANSI_ENABLE_ALTSCREEN "\x1b[?1049h"
#define ANSI_DISABLE_ALTSCREEN "\x1b[?1049l"

// Prints a single track row with step highlighting and note indicators.
static void print_track(const track_t *track, uint8_t track_number, bool is_selected) {
    if (is_selected)
        printf("#track %u > %-11s ", track_number + 1, track->name);
    else
        printf("#track %u _ %-11s ", track_number + 1, track->name);

    ghost_parameters_t *params = ghost_note_parameters();
    for (int i = 0; i < LOOPER_TOTAL_STEPS; ++i) {
        bool note_on = track->pattern[i];
        bool ghost_on =
            ((float)track->ghost_notes[i].probability / 100.0f) * params->ghost_intensity >
            (float)track->ghost_notes[i].rand_sample / 100.0f;
        bool fill_on = track->fill_pattern[i];
        if (note_on)
            printf("*");
        else if (fill_on)
            printf("+");
        else if (ghost_on)
            printf(".");
        else
            printf("_");
    }
    printf("\n");
}

static void print_step(uint8_t current_step) {
    printf("#step                  ");
    for (int i = 0; i < LOOPER_TOTAL_STEPS; ++i) {
        if (i == current_step)
            printf("^");
        else
            printf("_");
    }
    printf("\n");
}

// Displays the looper's playback state, connection status, and track patterns.
void display_update_looper_status(bool output_connected, const looper_status_t *looper,
                                  const track_t *tracks, size_t num_tracks) {
    const char *state_label = "WAITING";
    if (output_connected) {
        switch (looper->state) {
            case LOOPER_STATE_PLAYING:
            case LOOPER_STATE_TRACK_SWITCH:
            case LOOPER_STATE_SYNC_PLAYING:
                state_label = "PLAYING";
                break;
            case LOOPER_STATE_RECORDING:
                state_label = "RECORDING";
                break;
            case LOOPER_STATE_TAP_TEMPO:
                state_label = "TAP TEMPO";
                break;
            case LOOPER_STATE_SYNC_MUTE:
                state_label = "MUTE";
                break;
            default:
                break;
        }
    }
    printf("#state %s\n", state_label);

    printf("#bpm %3lu\n", looper->bpm);

    printf("#grid                  1   2   3   4   5   6   7   8\n");

    // Display tracks in order from cymbals to basses, like a typical drum machine.
    for (int8_t i = num_tracks - 1; i >= 0; i--)
        print_track(&tracks[i], i, i == looper->current_track);
    print_step(looper->current_step);
    fflush(stdout);
}
