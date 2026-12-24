#ifndef CC2_TIMER_H
#define CC2_TIMER_H

#include <stdint.h>

/*
 * Initialize the polled Timer 2 clock. This disables 8080 CPU interrupts for
 * the lifetime of the program because this SDK timer has no interrupt handler.
 */
void timer_init(void);

void timer_worker(void);

uint16_t timer_ticks(void);

#endif
