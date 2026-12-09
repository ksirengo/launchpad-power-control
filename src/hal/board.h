/*
 * board.h - LAUNCHXL-F28379D hardware layer (C2000Ware DriverLib).
 *
 *   EPWM1A/B  GPIO0 / GPIO1   leg A high / low side (complementary + dead band)
 *   EPWM2A/B  GPIO2 / GPIO3   leg B high / low side (inverter build only)
 *   ADCINA2   CH0             buck Vout     | inverter vC
 *   ADCINA3   CH1             inductor current
 *   ADCINB2   CH2             buck Vin      | inverter Vdc
 *   GPIO31    LED (LD10)      heartbeat / fault blink
 *
 * EPWM1 runs in up-down count mode at PWM_FREQ_HZ and triggers ADC SOCA at
 * the counter valley (centre of the low-side on-time, away from switching
 * edges). The end of the last conversion raises ADCA INT1, which runs the
 * control ISR. Compare values are shadow-loaded at the next valley.
 */
#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>
#include "../app/app.h"

void board_init(void);                     /* clocks, GPIO, ePWM, ADC, PIE   */
void board_start(void (*isr)(void));       /* register ISR, start time base  */
void board_read(app_meas_t *m);            /* ADC results -> physical units  */
void board_apply(const app_out_t *out);    /* duties + trip-zone gate enable */
void board_isr_ack(void);                  /* clear ADC flag, ack PIE group  */
bool board_adc_overflow(void);             /* ISR did not finish in time     */
void board_led_toggle(void);

#endif /* BOARD_H */
