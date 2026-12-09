/*
 * main.c - LAUNCHXL-F28379D power converter control loop.
 *
 * Build-time selection (see config.h / Makefile):
 *   APP_BUCK      synchronous buck, cascaded voltage/current PI
 *   APP_INVERTER  single-phase full bridge, unipolar SPWM, open or closed loop
 *
 * Operation from Code Composer Studio (Expressions window, continuous refresh):
 *   g_cmd.enable = 1    start (PWM released after checks pass)
 *   g_cmd.enable = 0    stop; also clears a latched fault
 *   g_cmd.ref           buck: output voltage [V]; inverter: AC peak [V]
 *   g_status            state (0 idle, 1 run, 2 fault), fault bits, ramped ref
 *   g_meas              latest measurements in physical units
 *   g_log_ref / g_log_meas   circular buffers for the CCS graph tool
 */
#include "driverlib.h"
#include "device.h"
#include "config.h"
#include "app/app.h"
#include "control/ctrl.h"
#include "hal/board.h"

/* ------------------------------------------------------------------------ */
/* Debugger-visible state                                                    */
/* ------------------------------------------------------------------------ */
volatile app_cmd_t    g_cmd    = { false, APP_DEFAULT_REF };
volatile app_status_t g_status = { APP_STATE_IDLE, 0U, 0.0f, 0.0f };
volatile app_meas_t   g_meas;
volatile uint32_t     g_isr_count  = 0U;
volatile uint32_t     g_overruns   = 0U;

#define LOG_LEN  400U   /* one 50 Hz cycle at 20 kHz, or 20 ms of buck data */
float g_log_ref[LOG_LEN];
float g_log_meas[LOG_LEN];
volatile uint16_t g_log_idx = 0U;
volatile uint16_t g_log_div = 1U;   /* log every Nth sample */

static __interrupt void control_isr(void);

/* ------------------------------------------------------------------------ */
void main(void)
{
    board_init();
    app_init();
    board_start(&control_isr);

    /* Background loop: LED heartbeat, slow in idle/run, fast on fault. */
    for (;;) {
        uint32_t ms = (g_status.state == APP_STATE_FAULT) ? 100U
                    : (g_status.state == APP_STATE_RUN)   ? 250U : 1000U;
        DEVICE_DELAY_US(ms * 1000U);
        board_led_toggle();
    }
}

/* ------------------------------------------------------------------------ */
/* Control ISR: runs once per PWM period at the end of the ADC conversions.  */
/* ------------------------------------------------------------------------ */
#pragma CODE_SECTION(control_isr, ".TI.ramfunc")
static __interrupt void control_isr(void)
{
    static uint16_t div = 0U;
    app_meas_t m;
    app_out_t  out;
    app_cmd_t  cmd;
    app_status_t st;

    board_read(&m);

    cmd = g_cmd;           /* snapshot the debugger-written command */
    st  = g_status;
    app_step(&cmd, &m, &out, &st);
    board_apply(&out);
    g_status = st;
    g_meas   = m;

    if (++div >= g_log_div) {
        div = 0U;
        g_log_ref[g_log_idx]  = st.ref_inst;
        g_log_meas[g_log_idx] = m.v_out;
        g_log_idx = (g_log_idx + 1U < LOG_LEN) ? (g_log_idx + 1U) : 0U;
    }

    g_isr_count++;
    if (board_adc_overflow()) {
        g_overruns++;   /* the ISR took longer than one PWM period */
    }
    board_isr_ack();
}
