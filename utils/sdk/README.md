# Compucolor II C SDK

A small C SDK for writing programs that run on the Compucolor II emulator.

## Layout

- `include/` — C headers (`cc2/*.h` plus standard C headers)
- `lib/` — runtime library sources
- `bin/cc2c` — compiler driver
- `runtime/crt0.asm` — startup code

## API Docs

- [Video](docs/video.md)
- [Input](docs/input.md)
- [I/O](docs/io.md)
- [Timer](docs/timer.md)
- [Standard C Library](docs/standard.md)

## Headers

### `cc2/video.h`
Screen geometry, colors, attributes, and drawing helpers. See header for full API.

Example:
```c
#include <cc2/video.h>
int main(void) {
    video_clear();
    video_write(0, 0, "Hello, Compucolor!");
    video_putc_attr(0, 1, 'A', VIDEO_ATTR(VIDEO_WHITE, VIDEO_BLUE));
    return 0;
}
```

### `cc2/input.h`
Keyboard matrix reading.

```c
#include <cc2/input.h>
uint8_t row = input_read_row(0);
```

### `cc2/io.h`
TMS5501 I/O and SMC5027 cursor/scroll helpers.

```c
#include <cc2/io.h>
cc2_tms_outport_write(0x0F);
cc2_smc_cursor_write(10, 5);
```

### `cc2/timer.h`
Polled timer (disables CPU interrupts).

```c
#include <cc2/timer.h>
timer_init();
timer_worker();
uint16_t t = timer_ticks();
```

## Building

Use `bin/cc2c` to compile a C program into a `.prg` runnable by the emulator.

```sh
utils/sdk/bin/cc2c program.c -o program.prg
```

```sh
utils/sdk/bin/cc2c program.c other.c -o program.prg
```
