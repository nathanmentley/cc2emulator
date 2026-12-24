#include <stdint.h>
#include <cc2/input.h>
#include <cc2/timer.h>
#include <cc2/video.h>

#define SEQUENCE_LENGTH          6
#define COUNTDOWN_SECONDS        (108U * 60U)
#define METER_WIDTH              28
#define METER_X                  94
#define METER_Y                  59

/* Timer 2 is roughly a tenth of a second per tick in the current emulator. */
#define TIMER_TICKS_PER_SECOND   10

#define KEY_NONE                 0xFF
#define KEY_ENTER                0xFE

static const uint8_t sequence[SEQUENCE_LENGTH] = {
    4, 8, 15, 16, 23, 42
};

static uint8_t key_latched;
static uint8_t meter_width = 0xFF;

static void format_time(uint16_t seconds, char *text)
{
    uint16_t minutes = seconds / 60;
    uint8_t remainder = (uint8_t)(seconds % 60);

    text[0] = (char)('0' + (minutes / 100));
    text[1] = (char)('0' + ((minutes / 10) % 10));
    text[2] = (char)('0' + (minutes % 10));
    text[3] = ':';
    text[4] = (char)('0' + (remainder / 10));
    text[5] = (char)('0' + (remainder % 10));
    text[6] = '\0';
}

/*
 * The SDK exposes the keyboard matrix directly. Digit keys are on rows 6-15,
 * bit 0; row 15 is zero and row 6 is nine. Return is row 2, bit 4.
 */
static uint8_t read_key(void)
{
    uint8_t row;

    for (row = 6; row <= 15; ++row)
    {
        if ((input_read_row(row) & 0x01) == 0)
            return (uint8_t)(15 - row);
    }

    if ((input_read_row(2) & 0x10) == 0)
        return KEY_ENTER;

    return KEY_NONE;
}

/* Convert a held matrix contact into one key event, not repeated digits. */
static uint8_t read_key_press(void)
{
    uint8_t key = read_key();

    if (key == KEY_NONE)
    {
        key_latched = 0;
        return KEY_NONE;
    }

    if (key_latched)
        return KEY_NONE;

    key_latched = 1;
    return key;
}

/* A geometric hatch emblem built from the SDK's plot-mode line primitives. */
static void draw_station_art(void)
{
    const uint8_t frame = VIDEO_TEAL;
    const uint8_t hatch = VIDEO_YELLOW;

    /* Octagonal outer hatch. */
    video_line_graphics(98, 8, 118, 8, frame, VIDEO_BLACK);
    video_line_graphics(118, 8, 124, 14, frame, VIDEO_BLACK);
    video_line_graphics(124, 14, 124, 44, frame, VIDEO_BLACK);
    video_line_graphics(124, 44, 118, 50, frame, VIDEO_BLACK);
    video_line_graphics(118, 50, 98, 50, frame, VIDEO_BLACK);
    video_line_graphics(98, 50, 92, 44, frame, VIDEO_BLACK);
    video_line_graphics(92, 44, 92, 14, frame, VIDEO_BLACK);
    video_line_graphics(92, 14, 98, 8, frame, VIDEO_BLACK);

    /* Inner wheel and cross-bars. */
    video_line_graphics(108, 17, 117, 29, hatch, VIDEO_BLACK);
    video_line_graphics(117, 29, 108, 41, hatch, VIDEO_BLACK);
    video_line_graphics(108, 41, 99, 29, hatch, VIDEO_BLACK);
    video_line_graphics(99, 29, 108, 17, hatch, VIDEO_BLACK);
    video_line_graphics(108, 22, 108, 36, frame, VIDEO_BLACK);
    video_line_graphics(103, 29, 113, 29, frame, VIDEO_BLACK);
    video_set_pixel(108, 29, 1, VIDEO_RED, VIDEO_BLACK);

    /* Countdown meter frame; its fill is updated independently. */
    video_rect_graphics(90, 56, 36, 9, frame, VIDEO_BLACK);
}

static void update_station_meter(uint16_t seconds_left, uint8_t expired)
{
    unsigned int width;
    unsigned int x;
    unsigned int y;
    uint8_t on;
    uint8_t foreground;

    width = (unsigned int)(
        (unsigned long)seconds_left * METER_WIDTH / COUNTDOWN_SECONDS
    );
    if (width > METER_WIDTH)
        width = METER_WIDTH;

    on = 1;
    foreground = expired ? VIDEO_RED : VIDEO_GREEN;

    if (meter_width == 0xFF)
        meter_width = 0;

    if (width > meter_width)
    {
        for (x = meter_width; x < width; ++x)
        {
            for (y = 0; y < 3; ++y)
                video_set_pixel(METER_X + x, METER_Y + y, on, foreground, VIDEO_BLACK);
        }
    }
    else
    {
        on = 0;
        for (x = width; x < meter_width; ++x)
        {
            for (y = 0; y < 3; ++y)
                video_set_pixel(METER_X + x, METER_Y + y, on, foreground, VIDEO_BLACK);
        }
    }

    meter_width = (uint8_t)width;
}

static void draw_static_screen(void)
{
    const uint8_t normal = VIDEO_ATTR(VIDEO_GREEN, VIDEO_BLACK);
    const uint8_t bright = VIDEO_ATTR(VIDEO_YELLOW, VIDEO_BLACK);

    video_clear_attr(' ', VIDEO_ATTR(VIDEO_GREEN, VIDEO_BLACK));

    video_write_attr(0, 0, "DHARMA INITIATIVE - THE SWAN", bright);
    video_hline(0, 1, 64, '-');
    video_write_attr(0, 3, "ENTER THE NUMBERS EVERY 108 MINUTES", normal);

    video_write_attr(0, 6, "TIME UNTIL SYSTEM FAILURE:", normal);

    video_write_attr(0, 10, "REQUIRED SEQUENCE:", normal);
    video_write_attr(0, 11, "4   8   15   16   23   42", bright);

    video_write_attr(0, 15, "NEXT NUMBER:", normal);
    video_write_attr(14, 15, "/ 6", normal);
    video_write_attr(0, 17, "CODE PROGRESS:", normal);
    video_write_attr(0, 19, "CURRENT ENTRY:", normal);

    draw_station_art();
}

static void update_time(uint16_t seconds_left, uint8_t expired)
{
    char time_text[7];
    const uint8_t attr = expired
        ? VIDEO_ATTR(VIDEO_RED, VIDEO_BLACK)
        : VIDEO_ATTR(VIDEO_YELLOW, VIDEO_BLACK);

    format_time(seconds_left, time_text);
    video_write_attr(29, 6, time_text, attr);
    update_station_meter(seconds_left, expired);
}

static void update_progress(uint8_t progress)
{
    char progress_text[4];
    char next_number[2];
    const uint8_t bright = VIDEO_ATTR(VIDEO_YELLOW, VIDEO_BLACK);

    progress_text[0] = (char)('0' + progress);
    progress_text[1] = '/';
    progress_text[2] = '6';
    progress_text[3] = '\0';
    next_number[0] = (char)('1' + progress);
    next_number[1] = '\0';

    video_write_attr(13, 15, next_number, bright);
    video_write_attr(16, 17, progress_text, bright);
}

static void update_entry(uint8_t entry_digits, uint8_t entry_value)
{
    char entry_text[3];

    entry_text[0] = '_';
    entry_text[1] = '_';
    entry_text[2] = '\0';
    if (entry_digits == 1)
        entry_text[1] = (char)('0' + entry_value);
    else if (entry_digits >= 2)
    {
        entry_text[0] = (char)('0' + (entry_value / 10));
        entry_text[1] = (char)('0' + (entry_value % 10));
    }

    video_write_attr(
        16, 19, entry_text,
        VIDEO_ATTR(VIDEO_YELLOW, VIDEO_BLACK)
    );
}

static void update_status(const char *message, uint8_t expired)
{
    video_fill_rect(0, 25, VIDEO_WIDTH, 1, ' ');
    video_write_attr(
        0, 25, message,
        expired
            ? VIDEO_ATTR(VIDEO_RED, VIDEO_BLACK)
            : VIDEO_ATTR(VIDEO_YELLOW, VIDEO_BLACK)
    );
}

static void update_instructions(uint8_t expired)
{
    video_fill_rect(0, 22, VIDEO_WIDTH, 1, ' ');
    video_write_attr(
        0, 22,
        expired
            ? "PRESS RETURN TO RESTART THE COUNTDOWN."
            : "TYPE EACH NUMBER, THEN PRESS RETURN.",
        VIDEO_ATTR(VIDEO_GREEN, VIDEO_BLACK)
    );
}

void main(void)
{
    uint16_t seconds_left = COUNTDOWN_SECONDS;
    uint16_t previous_ticks;
    uint16_t tick_remainder = 0;
    uint16_t now;
    uint16_t elapsed_ticks;
    uint8_t progress = 0;
    uint8_t entry_digits = 0;
    uint8_t entry_value = 0;
    uint8_t expired = 0;
    uint8_t time_changed;
    uint8_t key;

    video_set_scroll_origin(0);
    video_cursor_hide();
    draw_static_screen();
    timer_init();
    previous_ticks = timer_ticks();
    update_time(seconds_left, 0);
    update_progress(progress);
    update_entry(entry_digits, entry_value);
    update_instructions(0);
    update_status("ENTER THE SIX NUMBERS", 0);

    while (1)
    {
        timer_worker();
        now = timer_ticks();
        time_changed = 0;

        /* Unsigned subtraction also handles the 16-bit SDK tick rollover. */
        elapsed_ticks = (uint16_t)(now - previous_ticks);
        previous_ticks = now;
        tick_remainder = (uint16_t)(tick_remainder + elapsed_ticks);

        while (tick_remainder >= TIMER_TICKS_PER_SECOND && seconds_left > 0)
        {
            tick_remainder = (uint16_t)(tick_remainder - TIMER_TICKS_PER_SECOND);
            --seconds_left;
            time_changed = 1;
        }

        if (seconds_left == 0 && !expired)
        {
            expired = 1;
            update_instructions(1);
            update_status("!!! SYSTEM FAILURE !!!", 1);
        }

        if (time_changed)
            update_time(seconds_left, expired);

        key = read_key_press();

        if (expired)
        {
            if (key == KEY_ENTER)
            {
                seconds_left = COUNTDOWN_SECONDS;
                tick_remainder = 0;
                previous_ticks = now;
                progress = 0;
                entry_digits = 0;
                entry_value = 0;
                expired = 0;
                update_time(seconds_left, 0);
                update_progress(progress);
                update_entry(entry_digits, entry_value);
                update_instructions(0);
                update_status("ENTER THE SIX NUMBERS", 0);
            }
        }
        else if (key <= 9)
        {
            if (entry_digits < 2)
            {
                entry_value = (uint8_t)(entry_value * 10 + key);
                ++entry_digits;
                update_entry(entry_digits, entry_value);
            }
        }
        else if (key == KEY_ENTER && entry_digits > 0)
        {
            if (entry_value == sequence[progress])
            {
                ++progress;

                if (progress == SEQUENCE_LENGTH)
                {
                    seconds_left = COUNTDOWN_SECONDS;
                    tick_remainder = 0;
                    previous_ticks = now;
                    progress = 0;
                    update_time(seconds_left, 0);
                    update_status("CODE ACCEPTED - TIMER RESET", 0);
                }
                else
                {
                    update_status("CORRECT - KEEP GOING", 0);
                }

                update_progress(progress);
            }
            else
            {
                progress = 0;
                update_progress(progress);
                update_status("INCORRECT - START THE SEQUENCE OVER", 0);
            }

            entry_digits = 0;
            entry_value = 0;
            update_entry(entry_digits, entry_value);
        }
    }
}
