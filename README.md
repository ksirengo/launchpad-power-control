# launchpad-power-control

Closed-loop power converter firmware for the TI **LAUNCHXL-F28379D**
(C2000 Delfino, C2000Ware DriverLib). One code base, two power stages
selected at build time:

| Build | Power stage | Control |
|---|---|---|
| `APP=buck` | Synchronous buck (one half bridge) | Cascaded PI: output voltage → inductor current, with Vout/Vin feed-forward |
| `APP=inverter MODE=open` | Single-phase full bridge, LC filter | Unipolar SPWM, DC-link feed-forward |
| `APP=inverter MODE=closed` | Single-phase full bridge, LC filter | PR voltage loop + inner P current loop (active damping), C·dv/dt feed-forward |

The control code is separated from the hardware layer, so the exact code
that runs on the MCU is also unit-tested and simulated in closed loop on a
PC (`make test`, also run by CI).

> **Safety.** This firmware drives power switches. Wrong sensor scaling or
> gains can destroy hardware or hurt people. Review `src/config.h` against
> your hardware, start with a current-limited bench supply, and read
> [Bring-up](#bring-up) first. Provided as is, without warranty (see LICENSE).

## How it works

```
 EPWM1 (up-down, 20 kHz) ──SOCA @ counter zero──► ADCA: A2, A3   ADCB: B2
                                                     │ end of conversion
                                                     ▼
                                           ADCA INT1 → control_isr()   (every PWM period)
                                             board_read()   counts → volts / amps
                                             app_step()     state machine + control law
                                             board_apply()  duty → CMPA (shadow, loads at next zero)
                                                            pwm_on → trip-zone release / force
```

* **Sampling** at the counter valley, the middle of the low-side on-time,
  away from switching edges. In continuous conduction this gives the
  average inductor current directly.
* **Timing:** new duties take effect at the next counter zero, i.e. one
  PWM period of delay. The simulation models this delay.
* **Gate enable** goes through the ePWM trip zone: a one-shot trip forces
  both outputs of every leg low. The firmware boots with the outputs
  tripped, and they are only released when the application is running.
* **State machine:** `IDLE → RUN` on `enable` once the input-voltage checks
  pass. Over-current, over-voltage and input UV/OV latch `FAULT` and turn
  the switches off. Clearing `enable` returns to `IDLE` (the fault code
  stays visible until the next start).
* **Soft start:** the buck reference ramps from the present output voltage,
  so a pre-biased output is not discharged. The inverter amplitude ramps up
  from 0.

### Buck control

```
vref ─ramp─►(+)─► PI_v ─iref─►(+)─► PI_i ─vL─► duty = (vout + vL) / vin
            ▲−                ▲−
           vout               iL
```
With the Vin feed-forward, the inner loop controls the inductor voltage, so
its gains depend only on L: `Kp_i = 2π·f_ci·L`. The outer loop sees about
1/(sC), so `Kp_v = 2π·f_cv·C`. Both are computed from `BUCK_L_H`,
`BUCK_C_F` and the bandwidths in `config.h`. The current PI's limits follow
the real duty range, so anti-windup acts at the true actuator limit.

### Inverter control

```
dA = 0.5 + m/2,  dB = 0.5 − m/2,  m = v_inv / Vdc        (unipolar, 2·fsw ripple)

open loop :  v_inv = vref
closed    :  iref  = PR(vref − vC) + C·dvref/dt,  limited to ±INV_I_REF_MAX_A
             v_inv = vC + Kp_i·(iref − iL)
```
The PR resonant term is discretized with Tustin, prewarped at the output
frequency. Its resonant gain `Kr` sets the steady-state loop gain at
50/60 Hz. In closed loop the current reference clamp also acts as a current
limit: in simulation an output short is held at the clamp level instead of
tripping.

## Hardware connections

| Signal | MCU pin | Use |
|---|---|---|
| EPWM1A / EPWM1B | GPIO0 / GPIO1 | Leg A high / low side, complementary with dead band |
| EPWM2A / EPWM2B | GPIO2 / GPIO3 | Leg B high / low side (inverter build only) |
| ADCINA2 | CH0 | Buck Vout / inverter capacitor voltage |
| ADCINA3 | CH1 | Inductor current |
| ADCINB2 | CH2 | Buck Vin / inverter DC link |
| GPIO31 | LED LD10 | Blinks: 0.5 Hz idle, 2 Hz run, 5 Hz fault |

Find the header pin for each signal in the LAUNCHXL-F28379D user's guide /
pin-out sheet. Add analog conditioning on the sense lines (dividers,
isolated amplifiers, RC anti-aliasing) to keep every ADC pin inside
0…VREFHI. The gate driver must hold its outputs off while its inputs are
low or floating (the MCU is in reset or unprogrammed).

## Build

You need [Code Composer Studio](https://www.ti.com/tool/CCSTUDIO) (which
includes the C2000 compiler) and
[C2000Ware](https://www.ti.com/tool/C2000WARE) (also on GitHub as
[TexasInstruments/c2000ware-core-sdk](https://github.com/TexasInstruments/c2000ware-core-sdk)).

### Command line

```bash
make APP=buck C2000WARE=~/ti/C2000Ware_<version> CG_TOOL_ROOT=~/ti/ccs/tools/compiler/ti-cgt-c2000_<version>
```

```bash
make APP=inverter MODE=closed MEM=ram C2000WARE=... CG_TOOL_ROOT=...
```

Output: `build/<app>[_<mode>]_<mem>/launchpad_power_<app>.out`. `MEM=flash`
(default) runs standalone after reset. The ISR and control code are copied
to RAM at boot (`.TI.ramfunc`). `MEM=ram` is faster to iterate with under
the debugger.

### Code Composer Studio

1. *File → New → Project → C/C++ → Makefile Project with Existing Code*,
   select this folder, toolchain *none*.
2. In *Project → Properties → C/C++ Build*, set the build command to
   `make APP=buck C2000WARE=... CG_TOOL_ROOT=${CG_TOOL_ROOT}`.
3. Create a target configuration: *Texas Instruments XDS100v2 USB Debug
   Probe* + *TMS320F28379D* (the LaunchPad's on-board probe).
4. Launch the target configuration, connect to `C28xx_CPU1`, and load the
   `.out` file.

UniFlash can also program the flash build.

## Bring-up

1. **No power stage.** Flash the board. Check the PWM pins with a scope:
   with `g_cmd.enable = 0`, all outputs must stay low. Feed the ADC pins
   from a lab supply and check that `g_meas` reads the right values; fix
   `SENSE_*` and `ADC_VREF_V` in `config.h` until it does.
2. **Dead band and polarity.** With the gate drivers connected but no DC
   bus, set `enable = 1`. To pass the input-voltage check, temporarily feed
   CH2 with a voltage that reads as the nominal input. Scope the high- and
   low-side gate signals and check complementary switching with
   `DEADBAND_NS` gaps.
3. **Low voltage.** Use a current-limited supply at a fraction of nominal
   voltage, lower the protection thresholds, and use a resistive load.
   Inverter: start with `MODE=open`.
4. **Closed loop**, then nominal voltage and load steps. Watch `g_log_ref`
   and `g_log_meas` in CCS (*Tools → Graph → Single Time*, 400 samples,
   float).

**Debugger use:** the ePWM keeps running when the CPU halts
(`EPWM_EMULATION_FREE_RUN`). With the control loop stopped, the last duty
cycle stays applied. Don't halt or set breakpoints while the power stage is
energized. The Expressions window updates in real time without halting.

| Variable | Meaning |
|---|---|
| `g_cmd.enable` | 1 = run, 0 = stop / clear fault |
| `g_cmd.ref` | Buck output voltage [V], or inverter AC peak voltage [V] |
| `g_status.state` | 0 idle, 1 run, 2 fault |
| `g_status.fault` | Bits: 1 OCP, 2 OVP, 4 input UV, 8 input OV |
| `g_meas` | Latest Vout/vC, iL, Vin/Vdc |
| `g_overruns` | Number of times the ISR took longer than one PWM period |
| `g_log_div` | Log every Nth sample into `g_log_ref` / `g_log_meas` |

## Configuration

Everything hardware-specific is in [`src/config.h`](src/config.h): PWM
frequency, dead band, duty limits, ADC reference and per-channel
scale/offset, power-stage L and C, loop bandwidths and gains, and
protection thresholds. Set `BUCK_L_H` / `INV_L_H` to the inductance **at
operating current**. The simulated gain margins assume the real L and C are
within ±50 % of the configured values.

## Tests

```bash
make test
```

Runs on any PC with gcc or clang (no TI tools):

* **`test/test_ctrl.c`**: PI anti-windup, PR gain at f0 / 3·f0 and zero DC
  gain, ramp, phase accumulator, low-pass filter.
* **`test/sim.c`**: the real `app_buck.c` / `app_inverter.c` in closed loop
  with an averaged LC plant (RK4), including the one-period PWM delay:
  * soft start, regulation, load and input steps
  * short circuit (OCP trip, or current limit in closed loop)
  * fault latching and restart, input under-voltage
  * robustness: L and C at 50 % and 150 % of design, at rated load and no
    load

`make -C test csv` writes waveforms to `test/out/*.csv`.

`tools/check_firmware_syntax.sh <C2000Ware>` checks the hardware layer
against the real DriverLib headers using gcc (names, types, argument
counts). CI runs both. CI doesn't run the TI compiler, so build with CCS
before first use.

## Limitations / next steps

* **Protection is in software**, with up to one PWM period (50 µs) of
  latency. For real hardware, add a hardware trip: CMPSS comparators → ePWM
  X-BAR → trip zone (cycle-by-cycle or one-shot), and/or a gate driver with
  desaturation detection.
* The simulation uses an averaged model: no switching ripple, dead-time
  distortion, ADC quantization or sensor noise. Expect to re-tune on
  hardware.
* The control law runs on CPU1. The CLA and CPU2 are unused.
* Only the LAUNCHXL-F28379D is supported. Porting means changing
  `src/hal/` and the device paths in the `Makefile`; `src/app` and
  `src/control` are portable.

## Layout

```
src/
  config.h              all build-time parameters
  main.c                init, control ISR, debugger variables, data log
  hal/board_f28379d.c   ePWM, ADC, GPIO, interrupts (DriverLib)
  app/app_buck.c        buck state machine + cascaded PI
  app/app_inverter.c    inverter state machine + SPWM / PR control
  control/ctrl.c        PI, PR, ramp, phase accumulator, LPF (portable C)
test/                   host unit tests and closed-loop simulation
tools/                  firmware syntax check against C2000Ware headers
```

## License

MIT, see [LICENSE](LICENSE). C2000Ware and DriverLib are TI's and are not
included here; they are used under TI's license.
