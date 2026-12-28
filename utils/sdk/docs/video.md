# Video API (`cc2/video.h`)

See header for constants (`VIDEO_WIDTH`, colors, attributes, macros).

## Functions

- `void video_clear(void)` — clear screen with spaces/defaults.
- `void video_clear_attr(unsigned char ch, unsigned char attr)` — fill with char+attr.
- `void video_set_scroll_origin(unsigned int row)` — set first visible text row.
- `void video_putc(unsigned int x, unsigned int y, unsigned char ch)`
- `void video_putc_attr(unsigned int x, unsigned int y, unsigned char ch, unsigned char attr)`
- `void video_putc_tall(unsigned int x, unsigned int y, unsigned char ch, unsigned char attr)`
- `void video_write(unsigned int x, unsigned int y, const char *text)`
- `void video_write_attr(unsigned int x, unsigned int y, const char *text, unsigned char attr)`
- `void video_cursor_set(unsigned int x, unsigned int y)`
- `void video_cursor_hide(void)`
- `void video_plot_cell(unsigned int x, unsigned int y, unsigned char pattern, unsigned char fg, unsigned char bg)`
- `void video_hline(...)`, `video_vline(...)`, `video_rect(...)`, `video_fill_rect(...)`
- `void video_clear_graphics(unsigned char fg, unsigned char bg)`
- `unsigned char video_get_pixel(unsigned int x, unsigned int y)`
- `void video_set_pixel(unsigned int x, unsigned int y, unsigned char on, unsigned char fg, unsigned char bg)`
- `void video_hline_graphics(...)`, `video_vline_graphics(...)`, `video_rect_graphics(...)`, `video_fill_rect_graphics(...)`, `video_line_graphics(...)`

## Example
```c
#include <cc2/video.h>
int main(void){ video_clear(); video_write(0,0,"Hi"); return 0; }
```
