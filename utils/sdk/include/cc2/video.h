#ifndef CC2_VIDEO_H
#define CC2_VIDEO_H

/* Screen geometry */
#define VIDEO_WIDTH  64
#define VIDEO_HEIGHT 32
#define VIDEO_CELLS  (VIDEO_WIDTH * VIDEO_HEIGHT)

/* Graphics geometry */
#define VIDEO_GRAPHICS_WIDTH  128
#define VIDEO_GRAPHICS_HEIGHT 128

/* Video RAM */
#define VIDEO_RAM ((volatile unsigned char *)0x7000)

/* Hardware colors */
#define VIDEO_BLACK  0
#define VIDEO_RED    1
#define VIDEO_GREEN  2
#define VIDEO_YELLOW 3
#define VIDEO_BLUE   4
#define VIDEO_PURPLE 5
#define VIDEO_TEAL   6
#define VIDEO_WHITE  7

/* CCI status word / attribute byte */
#define VIDEO_ATTR_BLINK 0x40
#define VIDEO_ATTR_PLOT  0x80

#define VIDEO_ATTR(fg, bg) \
    (((fg) & 7) | (((bg) & 7) << 3))

#define VIDEO_ATTR_FLAGS(fg, bg, flags) \
    (VIDEO_ATTR(fg, bg) | (flags))

#define VIDEO_ATTR_BLINKING(fg, bg) \
    VIDEO_ATTR_FLAGS(fg, bg, VIDEO_ATTR_BLINK)

#define VIDEO_ATTR_PLOTTING(fg, bg) \
    VIDEO_ATTR_FLAGS(fg, bg, VIDEO_ATTR_PLOT)

/* Character byte controls */
#define VIDEO_CHAR_DOUBLE_HEIGHT(ch) \
    ((unsigned char)(ch) | 0x80)

/* Screen operations */
void video_clear(void);
void video_clear_attr(unsigned char ch, unsigned char attr);

/* Select the first visible text row (wraps within VIDEO_HEIGHT rows). */
void video_set_scroll_origin(unsigned int row);

/* Character operations */
void video_putc(unsigned int x, unsigned int y, unsigned char ch);
void video_putc_attr(unsigned int x, unsigned int y,
                     unsigned char ch, unsigned char attr);

void video_putc_tall(unsigned int x, unsigned int y,
                     unsigned char ch, unsigned char attr);

/* Text operations */
void video_write(unsigned int x, unsigned int y, const char *text);
void video_write_attr(unsigned int x, unsigned int y,
                      const char *text, unsigned char attr);

/* Position the hardware text cursor; out-of-range coordinates hide it. */
void video_cursor_set(unsigned int x, unsigned int y);
void video_cursor_hide(void);

/* Graphics plot operations */
void video_plot_cell(unsigned int x, unsigned int y,
                     unsigned char pattern,
                     unsigned char fg, unsigned char bg);

/* Drawing operations */
void video_hline(unsigned int x, unsigned int y,
                 unsigned int width, unsigned char ch);
void video_vline(unsigned int x, unsigned int y,
                 unsigned int height, unsigned char ch);
void video_rect(unsigned int x, unsigned int y,
                unsigned int width, unsigned int height,
                unsigned char ch);
void video_fill_rect(unsigned int x, unsigned int y,
                     unsigned int width, unsigned int height,
                     unsigned char ch);


/* Graphics pixel operations */
void video_clear_graphics(unsigned char fg, unsigned char bg);

unsigned char video_get_pixel(unsigned int x, unsigned int y);

void video_set_pixel(unsigned int x, unsigned int y,
                     unsigned char on,
                     unsigned char fg, unsigned char bg);

/* Graphics drawing operations */
void video_hline_graphics(unsigned int x, unsigned int y,
                          unsigned int width,
                          unsigned char fg, unsigned char bg);

void video_vline_graphics(unsigned int x, unsigned int y,
                          unsigned int height,
                          unsigned char fg, unsigned char bg);

void video_rect_graphics(unsigned int x, unsigned int y,
                         unsigned int width, unsigned int height,
                         unsigned char fg, unsigned char bg);

void video_fill_rect_graphics(unsigned int x, unsigned int y,
                              unsigned int width, unsigned int height,
                              unsigned char fg, unsigned char bg);

void video_line_graphics(unsigned int x0, unsigned int y0,
                         unsigned int x1, unsigned int y1,
                         unsigned char fg, unsigned char bg);

#endif
