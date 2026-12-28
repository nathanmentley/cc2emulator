# Timer API (`cc2/timer.h`)

- `void timer_init(void)` — init polled timer (disables interrupts).
- `void timer_worker(void)` — service timer.
- `uint16_t timer_ticks(void)` — elapsed ticks.

## Example
```c
#include <cc2/timer.h>
int main(void){ timer_init(); timer_worker(); return timer_ticks(); }
```
