#include <cc2/video.h>
#include <cc2/io.h>

static unsigned int video_offset(unsigned int x, unsigned int y)
{
    return (y * VIDEO_WIDTH + x) * 2;
}

void video_putc_attr(unsigned int x, unsigned int y,
                     unsigned char ch, unsigned char attr)
{
    unsigned int offset;

    if (x >= VIDEO_WIDTH || y >= VIDEO_HEIGHT) {
        return;
    }

    offset = video_offset(x, y);

    VIDEO_RAM[offset] = ch;
    VIDEO_RAM[offset + 1] = attr;
}

void video_putc(unsigned int x, unsigned int y, unsigned char ch)
{
    video_putc_attr(
        x, y, ch,
        VIDEO_ATTR(VIDEO_WHITE, VIDEO_BLACK)
    );
}

void video_clear_attr(unsigned char ch, unsigned char attr)
{
    unsigned int i;

    for (i = 0; i < VIDEO_CELLS; ++i) {
        VIDEO_RAM[i * 2] = ch;
        VIDEO_RAM[i * 2 + 1] = attr;
    }
}

void video_clear(void)
{
    video_clear_attr(
        ' ',
        VIDEO_ATTR(VIDEO_WHITE, VIDEO_BLACK)
    );
}

void video_set_scroll_origin(unsigned int row)
{
    row %= VIDEO_HEIGHT;

    /* The SMC5027 register stores the line before the first visible row. */
    cc2_smc_scroll_counter_write(
        (unsigned char)(row == 0 ? VIDEO_HEIGHT - 1 : row - 1)
    );
}

void video_write_attr(unsigned int x, unsigned int y,
                      const char *text, unsigned char attr)
{
    while (*text && x < VIDEO_WIDTH) {
        video_putc_attr(x, y, (unsigned char)*text, attr);
        ++text;
        ++x;
    }
}

void video_write(unsigned int x, unsigned int y, const char *text)
{
    video_write_attr(
        x, y, text,
        VIDEO_ATTR(VIDEO_WHITE, VIDEO_BLACK)
    );
}

void video_cursor_set(unsigned int x, unsigned int y)
{
    if (x >= VIDEO_WIDTH || y >= VIDEO_HEIGHT) {
        video_cursor_hide();
        return;
    }

    cc2_smc_cursor_write((uint8_t)x, (uint8_t)y);
}

void video_cursor_hide(void)
{
    /* The CRT only draws in-range cursor coordinates. */
    cc2_smc_cursor_write(0xFF, 0x3F);
}

void video_hline(unsigned int x, unsigned int y,
                 unsigned int width, unsigned char ch)
{
    unsigned int i;

    for (i = 0; i < width && x + i < VIDEO_WIDTH; ++i) {
        video_putc(x + i, y, ch);
    }
}

void video_vline(unsigned int x, unsigned int y,
                 unsigned int height, unsigned char ch)
{
    unsigned int i;

    for (i = 0; i < height && y + i < VIDEO_HEIGHT; ++i) {
        video_putc(x, y + i, ch);
    }
}

void video_rect(unsigned int x, unsigned int y,
                unsigned int width, unsigned int height,
                unsigned char ch)
{
    if (width == 0 || height == 0) {
        return;
    }

    video_hline(x, y, width, ch);
    video_hline(x, y + height - 1, width, ch);

    video_vline(x, y, height, ch);
    video_vline(x + width - 1, y, height, ch);
}

void video_fill_rect(unsigned int x, unsigned int y,
                     unsigned int width, unsigned int height,
                     unsigned char ch)
{
    unsigned int row;

    for (row = 0; row < height && y + row < VIDEO_HEIGHT; ++row) {
        video_hline(x, y + row, width, ch);
    }
}

void video_putc_tall(unsigned int x, unsigned int y,
                     unsigned char ch, unsigned char attr)
{
    video_putc_attr(
        x, y,
        VIDEO_CHAR_DOUBLE_HEIGHT(ch),
        attr & 0x7F
    );
}

void video_plot_cell(unsigned int x, unsigned int y,
                     unsigned char pattern,
                     unsigned char fg, unsigned char bg)
{
    video_putc_attr(
        x, y,
        pattern,
        VIDEO_ATTR_PLOTTING(fg, bg)
    );
}

void video_clear_graphics(unsigned char fg, unsigned char bg)
{
    unsigned int i;
    unsigned char attr;

    attr = VIDEO_ATTR_PLOTTING(fg, bg);

    for (i = 0; i < VIDEO_CELLS; ++i) {
        VIDEO_RAM[i * 2] = 0;
        VIDEO_RAM[i * 2 + 1] = attr;
    }
}

unsigned char video_get_pixel(unsigned int x, unsigned int y)
{
    unsigned int cell_x;
    unsigned int cell_y;
    unsigned int offset;
    unsigned char bit;

    if (x >= VIDEO_GRAPHICS_WIDTH ||
        y >= VIDEO_GRAPHICS_HEIGHT) {
        return 0;
    }

    cell_x = x / 2;
    cell_y = y / 4;

    offset = (cell_y * VIDEO_WIDTH + cell_x) * 2;

    /* Only plot-mode cells contain graphics pixels. */
    if (!(VIDEO_RAM[offset + 1] & VIDEO_ATTR_PLOT)) {
        return 0;
    }

    bit = (unsigned char)(((x % 2) * 4) + (y % 4));

    return (VIDEO_RAM[offset] & (1 << bit)) ? 1 : 0;
}

void video_set_pixel(unsigned int x, unsigned int y,
                     unsigned char on,
                     unsigned char fg, unsigned char bg)
{
    unsigned int cell_x;
    unsigned int cell_y;
    unsigned int offset;
    unsigned char bit;
    unsigned char pattern;
    unsigned char attr;

    if (x >= VIDEO_GRAPHICS_WIDTH ||
        y >= VIDEO_GRAPHICS_HEIGHT) {
        return;
    }

    cell_x = x / 2;
    cell_y = y / 4;

    offset = (cell_y * VIDEO_WIDTH + cell_x) * 2;

    bit = (unsigned char)(((x % 2) * 4) + (y % 4));

    attr = VIDEO_RAM[offset + 1];

    /*
     * Don't turn an ordinary text cell into a blank plot cell
     * just to clear a pixel that isn't there.
     */
    if (!(attr & VIDEO_ATTR_PLOT)) {
        if (!on) {
            return;
        }

        pattern = 0;
    } else {
        pattern = VIDEO_RAM[offset];
    }

    if (on) {
        pattern |= (unsigned char)(1 << bit);
    } else {
        pattern &= (unsigned char)~(1 << bit);
    }

    VIDEO_RAM[offset] = pattern;
    VIDEO_RAM[offset + 1] = VIDEO_ATTR_PLOTTING(fg, bg);
}

void video_hline_graphics(unsigned int x, unsigned int y,
                          unsigned int width,
                          unsigned char fg, unsigned char bg)
{
    if (y >= VIDEO_GRAPHICS_HEIGHT) {
        return;
    }

    while (width > 0 && x < VIDEO_GRAPHICS_WIDTH) {
        video_set_pixel(x, y, 1, fg, bg);
        ++x;
        --width;
    }
}

void video_vline_graphics(unsigned int x, unsigned int y,
                          unsigned int height,
                          unsigned char fg, unsigned char bg)
{
    if (x >= VIDEO_GRAPHICS_WIDTH) {
        return;
    }

    while (height > 0 && y < VIDEO_GRAPHICS_HEIGHT) {
        video_set_pixel(x, y, 1, fg, bg);
        ++y;
        --height;
    }
}

void video_rect_graphics(unsigned int x, unsigned int y,
                         unsigned int width, unsigned int height,
                         unsigned char fg, unsigned char bg)
{
    if (width == 0 || height == 0 ||
        x >= VIDEO_GRAPHICS_WIDTH ||
        y >= VIDEO_GRAPHICS_HEIGHT) {
        return;
    }

    video_hline_graphics(x, y, width, fg, bg);

    if (height > 1 &&
        height - 1 < VIDEO_GRAPHICS_HEIGHT - y) {
        video_hline_graphics(
            x, y + height - 1, width, fg, bg
        );
    }

    video_vline_graphics(x, y, height, fg, bg);

    if (width > 1 &&
        width - 1 < VIDEO_GRAPHICS_WIDTH - x) {
        video_vline_graphics(
            x + width - 1, y, height, fg, bg
        );
    }
}

void video_fill_rect_graphics(unsigned int x, unsigned int y,
                              unsigned int width, unsigned int height,
                              unsigned char fg, unsigned char bg)
{
    unsigned int row;

    if (x >= VIDEO_GRAPHICS_WIDTH ||
        y >= VIDEO_GRAPHICS_HEIGHT) {
        return;
    }

    for (row = 0;
         row < height && y < VIDEO_GRAPHICS_HEIGHT;
         ++row, ++y) {
        video_hline_graphics(x, y, width, fg, bg);
    }
}

void video_line_graphics(unsigned int x0, unsigned int y0,
                         unsigned int x1, unsigned int y1,
                         unsigned char fg, unsigned char bg)
{
    int dx;
    int dy;
    int sx;
    int sy;
    int err;
    int e2;

    /* Keep both endpoints inside the graphics area. */
    if (x0 >= VIDEO_GRAPHICS_WIDTH ||
        x1 >= VIDEO_GRAPHICS_WIDTH ||
        y0 >= VIDEO_GRAPHICS_HEIGHT ||
        y1 >= VIDEO_GRAPHICS_HEIGHT) {
        return;
    }

    dx = (int)x1 - (int)x0;
    dy = (int)y1 - (int)y0;

    sx = (dx < 0) ? -1 : 1;
    sy = (dy < 0) ? -1 : 1;

    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;

    err = dx - dy;

    while (1) {
        video_set_pixel(x0, y0, 1, fg, bg);

        if (x0 == x1 && y0 == y1) {
            break;
        }

        e2 = err * 2;

        if (e2 > -dy) {
            err -= dy;
            x0 = (unsigned int)((int)x0 + sx);
        }

        if (e2 < dx) {
            err += dx;
            y0 = (unsigned int)((int)y0 + sy);
        }
    }
}
