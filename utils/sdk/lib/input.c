#include <stdint.h>
#include <cc2/io.h>
#include <cc2/input.h>

uint8_t input_read_row(uint8_t row)
{
    uint8_t saved;
    uint8_t scan;
    uint8_t result;

    if (row > 15)
        return 0xFF;

    saved = cc2_tms_outport_shadow();

    /*
     * Select the serial device (bits 4-5 = 0) while scanning.
     * This is important because row bits 3 are also the floppy
     * write-enable bit.
     *
     * Preserve bit 6, clear bit 7 so modifier bits aren't merged
     * into the result.
     */
    scan = (uint8_t)((saved & 0x40) | row);

    cc2_tms_outport_write(scan);
    result = cc2_tms_keyboard_read();

    /* Restore the previous output-register state. */
    cc2_tms_outport_write(saved);

    return result;
}

uint8_t input_read_modifiers(void)
{
    uint8_t saved;
    uint8_t scan;
    uint8_t result;

    saved = cc2_tms_outport_shadow();

    /*
     * Select row zero, serial device, and enable modifier merging.
     * The modifier row's upper nibble appears in the read result's
     * upper nibble.
     */
    scan = (uint8_t)((saved & 0x40) | 0x80);

    cc2_tms_outport_write(scan);
    result = cc2_tms_keyboard_read();

    cc2_tms_outport_write(saved);

    return (uint8_t)(result >> 4);
}
