#ifndef CC2_IO_H
#define CC2_IO_H

#include <stdint.h>

/*
 * Read the TMS5501 keyboard input port.
 *
 * The selected matrix row is determined by the low four bits
 * of the TMS5501 output register.
 */
uint8_t cc2_tms_keyboard_read(void);

/*
 * Write the TMS5501 output register.
 *
 * This function maintains a software shadow because the output
 * register cannot be read back.
 *
 * Code that changes the TMS5501 output register should use this
 * function so the shadow remains accurate.
 */
void cc2_tms_outport_write(uint8_t value);

/* Return the software shadow of the output register. */
uint8_t cc2_tms_outport_shadow(void);


/* TMS5501 timer support */
void cc2_tms_timer2_start(uint8_t count);

void cc2_tms_interrupt_mask_write(uint8_t mask);

uint8_t cc2_tms_interrupt_read(void);

uint8_t cc2_tms_status_read(void);

/* Write the SMC5027 text cursor registers. */
void cc2_smc_cursor_write(uint8_t x, uint8_t y);

/* Write the SMC5027 scroll counter (low five bits select the current line). */
void cc2_smc_scroll_counter_write(uint8_t value);

#endif
