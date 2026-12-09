/*
 * app.h - Hardware-independent application interface.
 *
 * The ISR converts ADC results to physical units (app_meas_t), calls the
 * selected application's step function once per PWM period, and writes the
 * returned duty cycles to the ePWM modules. Applications never touch
 * hardware, so they can be simulated on a PC (see test/).
 */
#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stdint.h>
#include "../config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float v_out;  /* CH0: buck output voltage   | inverter capacitor voltage */
    float i_l;    /* CH1: inductor current      | inductor current           */
    float v_in;   /* CH2: buck input voltage    | DC-link voltage            */
    bool  hw_fault; /* gate driver reports a fault (or is not configured)    */
} app_meas_t;

/* Written from the debugger (CCS Expressions window) or a host interface. */
typedef struct {
    bool  enable;  /* 1 = start / run, 0 = stop (also clears a fault)       */
    float ref;     /* buck: Vout [V]   inverter: AC peak voltage [V]        */
} app_cmd_t;

typedef struct {
    float duty_a;  /* leg A (EPWM1) duty, 0..1                               */
    float duty_b;  /* leg B (EPWM2) duty, 0..1 (inverter only)               */
    bool  pwm_on;  /* false = all switches forced off via trip zone          */
} app_out_t;

typedef enum {
    APP_STATE_IDLE  = 0,
    APP_STATE_RUN   = 1,
    APP_STATE_FAULT = 2
} app_state_t;

/* Fault bits (latched until enable is cleared) */
#define APP_FAULT_OCP     0x0001U
#define APP_FAULT_OVP     0x0002U
#define APP_FAULT_VIN_UV  0x0004U
#define APP_FAULT_VIN_OV  0x0008U
#define APP_FAULT_DRIVER  0x0010U   /* gate-driver fault pin / setup failed */

typedef struct {
    app_state_t state;
    uint16_t    fault;
    float       ref_now;   /* ramped reference actually applied         */
    float       ref_inst;  /* instantaneous reference (inverter: sine)  */
} app_status_t;

/* --- Synchronous buck ---------------------------------------------------- */
void buck_init(void);
void buck_step(const app_cmd_t *cmd, const app_meas_t *m,
               app_out_t *out, app_status_t *st);

/* --- Single-phase inverter ----------------------------------------------- */
void inv_init(void);
void inv_step(const app_cmd_t *cmd, const app_meas_t *m,
              app_out_t *out, app_status_t *st);

/* --- Build-time selection ------------------------------------------------ */
#if (APP_SELECT == APP_BUCK)
#define app_init      buck_init
#define app_step      buck_step
#define APP_NUM_LEGS  1U
#define APP_DEFAULT_REF  BUCK_VOUT_REF_V
#else
#define app_init      inv_init
#define app_step      inv_step
#define APP_NUM_LEGS  2U
#define APP_DEFAULT_REF  INV_VAC_PEAK_V
#endif

#ifdef __cplusplus
}
#endif

#endif /* APP_H */
