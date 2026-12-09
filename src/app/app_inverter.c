/*
 * app_inverter.c - Single-phase full-bridge inverter, unipolar SPWM.
 *
 * Open loop  : v_inv_ref = vref                       (DC-link feed-forward only)
 * Closed loop: iref   = PR(vref - vC) + C*dvref/dt  (outer voltage loop)
 *              v_inv_ref = vC + Kp_i*(iref - iL)        (inner current loop)
 *
 * Modulation: m = v_inv_ref/Vdc, dA = 0.5 + m/2, dB = 0.5 - m/2, so the bridge
 * output vAB = (dA - dB)*Vdc = v_inv_ref and switches at 2*fsw (unipolar).
 */
#include "app.h"
#include "../control/ctrl.h"
#include <math.h>

static ctrl_pr_t    s_pr;
static ctrl_ramp_t  s_amp;
static ctrl_phase_t s_phase;
static ctrl_lpf_t   s_vdc_lpf;

#define INV_W0    (CTRL_2PI_F * INV_F_OUT_HZ)
#define INV_M_MAX (2.0f * (DUTY_MAX - 0.5f))

void inv_init(void)
{
    ctrl_pr_init(&s_pr, INV_V_KP, INV_V_KR, INV_W0, INV_V_WC_RAD_S, CTRL_TS,
                 -INV_I_REF_MAX_A, INV_I_REF_MAX_A);
    ctrl_ramp_init(&s_amp, INV_SOFTSTART_V_S, CTRL_TS, 0.0f);
    ctrl_phase_init(&s_phase, INV_F_OUT_HZ, CTRL_TS);
    /* DC-link filter well below 2*f_out to reject the 100/120 Hz ripple. */
    ctrl_lpf_init(&s_vdc_lpf, 20.0f, CTRL_TS, INV_VDC_NOM_V);
}

static uint16_t inv_check(const app_meas_t *m, float vdc)
{
    uint16_t f = 0U;
    if ((m->i_l > INV_OCP_A) || (m->i_l < -INV_OCP_A))     { f |= APP_FAULT_OCP; }
    if ((m->v_out > INV_OVP_V) || (m->v_out < -INV_OVP_V)) { f |= APP_FAULT_OVP; }
    if (vdc < INV_VDC_UV_V)                                { f |= APP_FAULT_VIN_UV; }
    if (vdc > INV_VDC_TRIP_V)                              { f |= APP_FAULT_VIN_OV; }
    if (m->hw_fault)                                       { f |= APP_FAULT_DRIVER; }
    return f;
}

static void inv_off(app_out_t *out)
{
    out->pwm_on = false;
    out->duty_a = 0.5f;
    out->duty_b = 0.5f;
}

RAMFUNC void inv_step(const app_cmd_t *cmd, const app_meas_t *m,
                      app_out_t *out, app_status_t *st)
{
    float vdc = ctrl_lpf_step(&s_vdc_lpf, m->v_in);

    switch (st->state) {
    case APP_STATE_IDLE:
        inv_off(out);
        if (cmd->enable) {
            s_vdc_lpf.y = m->v_in;
            uint16_t f = inv_check(m, m->v_in);
            if (f != 0U) {
                st->fault = f;
                st->state = APP_STATE_FAULT;
            } else {
                st->fault     = 0U;
                s_amp.y       = 0.0f;
                s_phase.theta = 0.0f;
                ctrl_pr_reset(&s_pr);
                st->state = APP_STATE_RUN;
            }
        }
        break;

    case APP_STATE_RUN: {
        uint16_t f = inv_check(m, vdc);
        if (f != 0U) {
            st->fault = f;
            st->state = APP_STATE_FAULT;
            inv_off(out);
            break;
        }
        if (!cmd->enable) {
            st->state = APP_STATE_IDLE;
            inv_off(out);
            break;
        }

        float amp  = ctrl_ramp_step(&s_amp,
                         ctrl_clamp(cmd->ref, 0.0f, 0.95f * INV_M_MAX * vdc));
        float th   = ctrl_phase_step(&s_phase);
        float vref = amp * sinf(th);
        float vinv;

#if (CONTROL_MODE == CTRL_CLOSED_LOOP)
        float iff  = INV_C_F * INV_W0 * amp * cosf(th);   /* C*dvref/dt */
        float iref = ctrl_clamp(ctrl_pr_step(&s_pr, vref - m->v_out) + iff,
                                -INV_I_REF_MAX_A, INV_I_REF_MAX_A);
        vinv = m->v_out + INV_I_KP_OHM * (iref - m->i_l);
#else
        vinv = vref;
#endif

        float mi = ctrl_clamp(vinv / vdc, -INV_M_MAX, INV_M_MAX);
        out->duty_a = 0.5f + 0.5f * mi;
        out->duty_b = 0.5f - 0.5f * mi;
        out->pwm_on = true;
        st->ref_now  = amp;
        st->ref_inst = vref;
        break;
    }

    case APP_STATE_FAULT:
    default:
        inv_off(out);
        if (!cmd->enable) {
            st->state = APP_STATE_IDLE;
        }
        break;
    }
}
