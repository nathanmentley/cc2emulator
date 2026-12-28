# I/O API (`cc2/io.h`)

TMS5501 and SMC5027 helpers.

- `uint8_t cc2_tms_keyboard_read(void)`
- `void cc2_tms_outport_write(uint8_t value)`
- `uint8_t cc2_tms_outport_shadow(void)`
- `void cc2_tms_timer2_start(uint8_t count)`
- `void cc2_tms_interrupt_mask_write(uint8_t mask)`
- `uint8_t cc2_tms_interrupt_read(void)`
- `uint8_t cc2_tms_status_read(void)`
- `void cc2_smc_cursor_write(uint8_t x, uint8_t y)`
- `void cc2_smc_scroll_counter_write(uint8_t value)`

## Example
```c
#include <cc2/io.h>
int main(void){ cc2_tms_outport_write(0x0F); cc2_smc_cursor_write(5,5); return 0; }
```
