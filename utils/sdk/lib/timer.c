#include <stdint.h>
#include <cc2/io.h>
#include <cc2/timer.h>

#define TIMER2_RELOAD 255
#define TIMER2_VECTOR 0xCF
#define TIMER2_MASK   0x02

static uint16_t ticks;

void timer_init(void)
{
    /*
     * This SDK timer is polled, not serviced by an interrupt handler. Keep
     * the ROM's enabled CPU interrupts from consuming Timer 2's RST 1 before
     * timer_worker() can acknowledge it through port 2.
     */
#asm
    di
#endasm

    ticks = 0;

    /* Enable Timer 2 interrupts only. */
    cc2_tms_interrupt_mask_write(TIMER2_MASK);

    /* Discard a stale Timer 2 event left by the ROM or an earlier run. */
    (void)cc2_tms_interrupt_read();

    /* Start Timer 2. */
    cc2_tms_timer2_start(TIMER2_RELOAD);
}

void timer_worker(void)
{
    uint8_t status = cc2_tms_status_read();

    if ((status & 0x20) == 0)
        return;

    uint8_t vector = cc2_tms_interrupt_read();

    if (vector == TIMER2_VECTOR)
    {
        ticks++;
        cc2_tms_timer2_start(TIMER2_RELOAD);
    }
}

uint16_t timer_ticks(void)
{
    return ticks;
}
