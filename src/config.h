/*
 * config.h - Build-time configuration.
 *
 * >>> Review EVERY value in this file against your own power stage and
 * >>> sensing circuit before connecting a power supply.
 *
 * Select the application at build time:
 *     make APP=buck        (or -DAPP_SELECT=APP_BUCK)
 *     make APP=inverter    (or -DAPP_SELECT=APP_INVERTER)
 */
#ifndef CONFIG_H
#define CONFIG_H

#define APP_BUCK      1
#define APP_INVERTER  2

#ifndef APP_SELECT
#define APP_SELECT    APP_BUCK
#endif

#if (APP_SELECT != APP_BUCK) && (APP_SELECT != APP_INVERTER)
#error "APP_SELECT must be APP_BUCK or APP_INVERTER"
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
#define DUTY_MAX           0.98f

/* ======================================================================== */
/* ADC sensing                                                              */
/*   physical = (adc_volts - OFFSET_V) * SCALE                              */
/* Channels: CH0 = ADCINA2, CH1 = ADCINA3, CH2 = ADCINB2 (12-bit, single-  */
/* ended, all sampled at the PWM counter valley).                          */
/* ======================================================================== */
#define ADC_VREF_V         3.0f   /* VREFHI on your board: CHECK THIS        */
#define ADC_FULL_SCALE     4096.0f

#if (APP_SELECT == APP_BUCK)
/* CH0: output voltage, resistor divider 1:10 (0..30 V)                    */
#define SENSE_CH0_SCALE     10.0f
#define SENSE_CH0_OFFSET_V  0.0f
/* CH1: inductor current, 100 mV/A sensor biased at 1.5 V (+/-15 A)        */
#define SENSE_CH1_SCALE     10.0f
#define SENSE_CH1_OFFSET_V  1.5f
/* CH2: input voltage, divider 1:20 (0..60 V)                              */
#define SENSE_CH2_SCALE     20.0f
#define SENSE_CH2_OFFSET_V  0.0f
#else
/* CH0: AC output (capacitor) voltage, differential amp, 1.5 V bias,       */
/*      1/40 gain (+/-60 V)                                                */
#define SENSE_CH0_SCALE     40.0f
#define SENSE_CH0_OFFSET_V  1.5f
/* CH1: inductor current, 100 mV/A sensor biased at 1.5 V (+/-15 A)        */
#define SENSE_CH1_SCALE     10.0f
#define SENSE_CH1_OFFSET_V  1.5f
/* CH2: DC-link voltage, divider 1:40 (0..120 V)                           */
#define SENSE_CH2_SCALE     40.0f
#define SENSE_CH2_OFFSET_V  0.0f
#endif

/* ======================================================================== */
/* Synchronous buck converter (APP_BUCK)                                    */
/* Cascaded control: outer PI on output voltage -> inductor current ref,   */
/* inner PI on inductor current -> inductor voltage, plus Vout/Vin         */
/* feed-forward to duty.                                                   */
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
/* Unipolar SPWM: leg A = EPWM1, leg B = EPWM2, LC output filter.          */
/* ======================================================================== */
#define INV_OPEN_LOOP       0
#define INV_CLOSED_LOOP     1
#ifndef INV_CONTROL_MODE
#define INV_CONTROL_MODE    INV_OPEN_LOOP   /* start open loop on new hardware */
#endif

#define INV_F_OUT_HZ        50.0f     /* 50 or 60 Hz                        */
#define INV_VAC_PEAK_V      24.0f     /* output voltage amplitude           */
#define INV_SOFTSTART_V_S   48.0f     /* amplitude slew rate, V/s           */
#define INV_VDC_NOM_V       48.0f
#define INV_L_H             1.0e-3f   /* filter inductor                    */
#define INV_C_F             10e-6f    /* filter capacitor                   */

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
#define INV_VDC_UV_V        30.0f
#define INV_VDC_OV_V        60.0f

#endif /* CONFIG_H */
