/*
 * config.h - Build-time configuration.
 *
 * >>> Review EVERY value in this file against your own power stage and
 * >>> sensing circuit before connecting a power supply.
 *
 * Selected from the Makefile:
 *     BOARD=f28379d | f280049c_drv8323rs      -> BOARD_SELECT
 *     APP=buck | inverter                     -> APP_SELECT
 *     MODE=open | closed                      -> CONTROL_MODE
 */
#ifndef CONFIG_H
#define CONFIG_H

/* ======================================================================== */
/* Build selection                                                          */
/* ======================================================================== */
#define BOARD_F28379D             1  /* LAUNCHXL-F28379D, your own power stage */
#define BOARD_F280049C_DRV8323RS  2  /* LAUNCHXL-F280049C + BOOSTXL-DRV8323RS  */

#define APP_BUCK      1
#define APP_INVERTER  2

#define CTRL_OPEN_LOOP    0
#define CTRL_CLOSED_LOOP  1

#ifndef BOARD_SELECT
#define BOARD_SELECT  BOARD_F28379D
#endif
#ifndef APP_SELECT
#define APP_SELECT    APP_BUCK
#endif
#ifndef CONTROL_MODE
#define CONTROL_MODE  CTRL_OPEN_LOOP   /* start open loop on new hardware */
#endif

#if (BOARD_SELECT != BOARD_F28379D) && (BOARD_SELECT != BOARD_F280049C_DRV8323RS)
#error "BOARD_SELECT must be BOARD_F28379D or BOARD_F280049C_DRV8323RS"
#endif
#if (APP_SELECT != APP_BUCK) && (APP_SELECT != APP_INVERTER)
#error "APP_SELECT must be APP_BUCK or APP_INVERTER"
#endif
#if (CONTROL_MODE != CTRL_OPEN_LOOP) && (CONTROL_MODE != CTRL_CLOSED_LOOP)
#error "CONTROL_MODE must be CTRL_OPEN_LOOP or CTRL_CLOSED_LOOP"
#endif

/* ======================================================================== */
/* Timing                                                                   */
/* ======================================================================== */
#define PWM_FREQ_HZ        20000.0f     /* switching frequency              */
#define CTRL_TS            (1.0f / PWM_FREQ_HZ)  /* control runs every period */
#define DEADBAND_NS        300U         /* rising- and falling-edge delay   */

/* Duty limits keep a minimum pulse for bootstrap gate drivers and leave
 * room for the dead band. */
#define DUTY_MIN           0.02f
#if (BOARD_SELECT == BOARD_F280049C_DRV8323RS)
/* The DRV8323RS EVM senses current with low-side shunts, valid only while
 * the low-side FET conducts (centred on the ADC sample at the counter
 * valley). 0.90 leaves a 5 us window for the amplifier to settle. */
#define DUTY_MAX           0.90f
#else
#define DUTY_MAX           0.98f
#endif

/* ======================================================================== */
/* ADC sensing                                                              */
/*   physical = (adc_volts - OFFSET_V) * SCALE                              */
/*   CH0 = output voltage (buck Vout / inverter vC)                        */
/*   CH1 = inductor current                                                */
/*   CH2 = input voltage (buck Vin / inverter DC link)                     */
/* The pins behind each channel are listed in the board's src/hal file.     */
/* ======================================================================== */
#define ADC_FULL_SCALE     4096.0f

#if (BOARD_SELECT == BOARD_F28379D)
/* ---- LAUNCHXL-F28379D with your own sensing circuit ---------------------- */
#define ADC_VREF_V         3.0f   /* VREFHI on your board: CHECK THIS        */
#if (APP_SELECT == APP_BUCK)
#define SENSE_CH0_SCALE     10.0f  /* Vout, divider 1:10 (0..30 V)           */
#define SENSE_CH0_OFFSET_V  0.0f
#define SENSE_CH1_SCALE     10.0f  /* iL, 100 mV/A sensor, 1.5 V bias        */
#define SENSE_CH1_OFFSET_V  1.5f
#define SENSE_CH2_SCALE     20.0f  /* Vin, divider 1:20 (0..60 V)            */
#define SENSE_CH2_OFFSET_V  0.0f
#else
#define SENSE_CH0_SCALE     40.0f  /* vC, diff. amp 1/40, 1.5 V bias         */
#define SENSE_CH0_OFFSET_V  1.5f
#define SENSE_CH1_SCALE     10.0f  /* iL, 100 mV/A sensor, 1.5 V bias        */
#define SENSE_CH1_OFFSET_V  1.5f
#define SENSE_CH2_SCALE     40.0f  /* Vdc, divider 1:40 (0..120 V)           */
#define SENSE_CH2_OFFSET_V  0.0f
#endif
#define BOARD_VIN_MAX_V     100.0f /* set to your power stage's rating        */

#else
/* ---- LAUNCHXL-F280049C + BOOSTXL-DRV8323RS ------------------------------- */
#define ADC_VREF_V         3.3f   /* internal 3.3 V reference (set in HAL)   */

/* CH1: phase-A low-side shunt through the DRV8323RS current amplifier.
 *   I = (V - offset) / (R_shunt * gain). The offset is measured at boot
 *   (CAL pin), so SENSE_CH1_OFFSET_V is only the starting value.
 *   ISENSE_SIGN: check on the bench (README, bring-up step 3) and flip it
 *   if the current reads negative while the buck delivers power. */
#define DRV_SHUNT_OHM       0.007f /* "R007" shunts on the EVM: CONFIRM       */
#define DRV_CSA_GAIN        10.0f  /* written over SPI: 5, 10, 20 or 40 V/V   */
#define ISENSE_SIGN         (1.0f)
#define SENSE_CH1_SCALE     (ISENSE_SIGN / (DRV_SHUNT_OHM * DRV_CSA_GAIN))
#define SENSE_CH1_OFFSET_V  1.65f  /* VREF/2, bidirectional                   */

/* CH2: VSENVM, the EVM's supply-voltage divider (after the J3.29 rework).
 *   PLACEHOLDER: the ratio is not in the user's guide. Measure it (apply a
 *   known supply, read g_meas.v_in) and correct this before raising power. */
#define SENSE_CH2_SCALE     20.0f
#define SENSE_CH2_OFFSET_V  0.0f

/* CH0: external output-voltage sensing into LaunchPad J7.63 (ADCINA6). */
#if (APP_SELECT == APP_BUCK)
#define SENSE_CH0_SCALE     10.0f  /* divider 1:10 (0..33 V)                  */
#define SENSE_CH0_OFFSET_V  0.0f
#else
#define SENSE_CH0_SCALE     40.0f  /* diff. amp 1/40 around 1.65 V (+/-66 V)  */
#define SENSE_CH0_OFFSET_V  1.65f
#endif
#define BOARD_VIN_MAX_V     54.0f  /* BOOSTXL-DRV8323Rx: 6 to 54 V            */
#endif

/* ======================================================================== */
/* Synchronous buck converter (APP_BUCK)                                    */
/* Closed loop: outer PI on output voltage -> inductor current ref, inner  */
/* PI on inductor current -> inductor voltage, plus Vout/Vin feed-forward. */
/* Open loop:   duty = vref / Vin (bring-up and sensor checks).            */
/* ======================================================================== */
#define BUCK_L_H            100e-6f   /* power inductor                     */
#define BUCK_C_F            220e-6f   /* output capacitor                   */
#define BUCK_VIN_NOM_V      24.0f
#define BUCK_VOUT_REF_V     12.0f
#define BUCK_SOFTSTART_V_S  50.0f     /* reference slew rate, V/s           */

#define BUCK_I_LOOP_BW_HZ   1000.0f   /* current-loop crossover (~57 deg PM) */
#define BUCK_V_LOOP_BW_HZ   300.0f    /* voltage-loop crossover             */
#define BUCK_I_REF_MAX_A    8.0f      /* current-reference clamp            */
#define BUCK_I_REF_MIN_A    (-2.0f)   /* allow a little reverse current     */

/* Protection (latched, software, checked every control period) */
#define BUCK_OCP_A          12.0f
#define BUCK_OVP_V          16.0f
#define BUCK_VIN_UV_V       15.0f     /* refuse to start below this         */
#define BUCK_VIN_OV_V       32.0f

/* ======================================================================== */
/* Single-phase full-bridge inverter (APP_INVERTER)                         */
/* Unipolar SPWM on legs A and B, LC output filter.                        */
/* ======================================================================== */
#define INV_F_OUT_HZ        50.0f     /* 50 or 60 Hz                        */
#define INV_VAC_PEAK_V      24.0f     /* output voltage amplitude           */
#define INV_SOFTSTART_V_S   48.0f     /* amplitude slew rate, V/s           */
#define INV_L_H             1.0e-3f   /* filter inductor                    */
#define INV_C_F             10e-6f    /* filter capacitor                   */

#if (BOARD_SELECT == BOARD_F280049C_DRV8323RS)
#define INV_VDC_NOM_V       42.0f     /* margin below the 54 V board limit  */
#define INV_VDC_UV_V        32.0f
#define INV_VDC_OV_V        50.0f
#else
#define INV_VDC_NOM_V       48.0f
#define INV_VDC_UV_V        30.0f
#define INV_VDC_OV_V        60.0f
#endif

/* Closed loop: outer PR on capacitor voltage -> current ref,               */
/* inner P on inductor current (also damps the LC resonance).               */
#define INV_I_KP_OHM        5.0f      /* inner P gain, V/A                  */
#define INV_V_KP            0.07f     /* PR proportional gain, A/V          */
#define INV_V_KR            100.0f    /* PR resonant gain = loop gain at f0  */
#define INV_V_WC_RAD_S      1.0f      /* PR resonant bandwidth, rad/s; keep  */
                                      /* 2*KR*WC well below ~2000 (stability) */
#define INV_I_REF_MAX_A     8.0f

/* Protection */
#define INV_OCP_A           10.0f     /* instantaneous |iL|                 */
#define INV_OVP_V           40.0f     /* instantaneous |vC|                 */

/* ======================================================================== */
/* Effective input over-voltage trips: never above the power board rating.  */
/* ======================================================================== */
#define CFG_MIN(a, b)       (((a) < (b)) ? (a) : (b))
#define BUCK_VIN_TRIP_V     CFG_MIN(BUCK_VIN_OV_V, BOARD_VIN_MAX_V)
#define INV_VDC_TRIP_V      CFG_MIN(INV_VDC_OV_V, BOARD_VIN_MAX_V)

#endif /* CONFIG_H */
