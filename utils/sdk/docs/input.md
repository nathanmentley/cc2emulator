# Input API (`cc2/input.h`)

- `uint8_t input_read_row(uint8_t row)` — read a keyboard matrix row.
- `uint8_t input_read_modifiers(void)` — read modifier keys.

## Example
```c
#include <cc2/input.h>
int main(void){ uint8_t row = input_read_row(0); return row; }
```
