#include <stdint.h>
#include <cc2/io.h>

/*
 * The TMS5501 output register is initialized to zero by the
 * emulator's reset sequence.
 */
static uint8_t outport_shadow = 0;

uint8_t cc2_tms_keyboard_read(void)
{
#asm
    in 1
    ld l,a
    ld h,0
#endasm
}

void cc2_tms_outport_write(uint8_t value)
{
    outport_shadow = value;

#asm
    ld hl,2
    add hl,sp
    ld a,(hl)
    out 7
#endasm
}

uint8_t cc2_tms_outport_shadow(void)
{
    return outport_shadow;
}

void cc2_tms_timer2_start(uint8_t count)
{
#asm
    ld hl,2
    add hl,sp
    ld a,(hl)
    out 10
#endasm
}

void cc2_tms_interrupt_mask_write(uint8_t mask)
{
#asm
    ld hl,2
    add hl,sp
    ld a,(hl)
    out 8
#endasm
}

uint8_t cc2_tms_interrupt_read(void)
{
#asm
    in 2
    ld l,a
    ld h,0
#endasm
}

uint8_t cc2_tms_status_read(void)
{
#asm
    in 3
    ld l,a
    ld h,0
#endasm
}

void cc2_smc_cursor_write(uint8_t x, uint8_t y)
{
#asm
    /* sccz80 stacks the last byte argument at SP+2 and the first at SP+4. */
    ld hl,4
    add hl,sp
    ld a,(hl)
    out 108

    ld hl,2
    add hl,sp
    ld a,(hl)
    out 109
#endasm
}

void cc2_smc_scroll_counter_write(uint8_t value)
{
#asm
    ld hl,2
    add hl,sp
    ld a,(hl)
    out 102
#endasm
}
