# launchpad-power-control

Power converter firmware for TI C2000 LaunchPads (C2000Ware DriverLib).
One code base. Board, power stage and control mode are chosen at build time:

| Board (`BOARD=`) | Hardware |
|---|---|
| `f28379d` (default) | LAUNCHXL-F28379D with your own power stage and sensing |
| `f280049c` | LAUNCHXL-F280049C + BOOSTXL-DRV8323RS (two of its three half bridges) |

| Build | Power stage | `MODE=open` (default) | `MODE=closed` |
|---|---|---|---|
| `APP=buck` (default) | Synchronous buck (one half bridge) | duty = Vref / Vin | Cascaded PI: output voltage → inductor current, Vin feed-forward |
| `APP=inverter` | Single-phase full bridge, LC filter | Unipolar SPWM, DC-link feed-forward | PR voltage loop + inner P current loop (active damping), C·dv/dt feed-forward |

The control code is separated from the hardware layer, so the code that
runs on the MCU is also unit-tested and simulated in closed loop on a PC
for both boards and both modes (`make test`, also run by CI).

> **Safety.** This firmware drives power switches. Wrong sensor scaling or
> gains can destroy hardware or hurt people. Review `src/config.h` against
> your hardware, start with a current-limited bench supply, and read
> [Bring-up](#bring-up) first. Provided as is, without warranty (see LICENSE).

## How it works

```
 ePWM leg A (up-down, 20 kHz) ──SOCA @ counter zero──► ADC conversions
                                                          │ end of conversion
                                                          ▼
                                                ADCA INT1 → control_isr()   (every PWM period)
                                                  board_read()   counts → volts / amps, driver fault
                                                  app_step()     state machine + control law
                                                  board_apply()  duty → CMPA (shadow, loads at next zero)
                                                                 pwm_on → trip-zone release / force
```

* **Sampling** at the counter valley, the middle of the low-side on-time,
  away from switching edges. In continuous conduction this gives the
  average inductor current directly. It is also where the DRV8323's
  low-side shunt amplifiers are valid.
* **Timing:** new duties take effect at the next counter zero, i.e. one
  PWM period of delay. The simulation models this delay.
* **Gate enable** goes through the ePWM trip zone: a one-shot trip forces
  both outputs of every leg low. The firmware boots with the outputs
  tripped, and they are only released when the application is running.
* **State machine:** `IDLE → RUN` on `enable` once the input-voltage checks
  pass. Over-current, over-voltage, input UV/OV and a gate-driver fault
  latch `FAULT` and turn the switches off. Clearing `enable` returns to
  `IDLE` (the fault code stays visible until the next start).
* **Soft start:** the buck reference ramps from the present output voltage,
  so a pre-biased output is not discharged. The inverter amplitude ramps up
  from 0.

### Buck control

```
open loop :  duty = vref / vin
closed    :  vref ─ramp─►(+)─► PI_v ─iref─►(+)─► PI_i ─vL─► duty = (vout + vL) / vin
                         ▲−                ▲−
                        vout               iL
```
With the Vin feed-forward, the inner loop controls the inductor voltage, so
its gains depend only on L: `Kp_i = 2π·f_ci·L`. The outer loop sees about
1/(sC), so `Kp_v = 2π·f_cv·C`. Both are computed from `BUCK_L_H`,
`BUCK_C_F` and the bandwidths in `config.h`. The current PI's limits follow
the real duty range, so anti-windup acts at the true actuator limit.

Open loop has no damping: with no load the LC filter rings at each
reference step (the simulation checks it stays bounded). Use a resistive
load for open-loop tests.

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

## Hardware: LAUNCHXL-F280049C + BOOSTXL-DRV8323RS

Full pin table, how the EVM headers line up with the LaunchPad, and sources:
[`docs/pinmap_f280049c_drv8323rs.md`](docs/pinmap_f280049c_drv8323rs.md).
Wiring diagram: [`docs/connection_map_f280049c_drv8323rs.pdf`](docs/connection_map_f280049c_drv8323rs.pdf).

Plug the EVM onto **BoosterPack site 1** (J1–J4) after the reworks below.

| Signal | LaunchPad | F280049C | Use |
|---|---|---|---|
| INHA / INLA | J4.40 / J4.39 | GPIO10 / 11, EPWM6A/B | Leg A (buck switch node = OUTA) |
| INHB / INLB | J4.38 / J4.37 | GPIO8 / 9, EPWM5A/B | Leg B (inverter only; load between OUTA and OUTB) |
| INHC / INLC | J4.36 / J4.35 | GPIO4 / 5 | Held low: phase C off |
| SCLK / SDI / SDO | J1.7 / J2.15 / J2.14 | SPI-A GPIO56 / 16 / 17 | DRV8323RS configuration |
| nSCS | J2.12 | GPIO23 | Chip select (also LED4, flickers) |
| CAL | J2.11 | GPIO59 | Current-amplifier offset calibration at start |
| ENABLE | **J1.9** (rework) | GPIO37 | Gate driver on |
| nFAULT | J1.8 | ADCINC4 | Sampled each cycle, low = fault |
| ISENA | J3.28 | ADCINC0 | CH1: inductor current (phase A shunt) |
| VSENVM | **J3.29** (rework) | ADCINA9 | CH2: Vin / DC link |
| your Vout / vC sensing | J7.63 (site 2) | ADCINA6 | CH0: buck output / inverter capacitor voltage |
| LED LD5 | – | GPIO34 | Blinks: 0.5 Hz idle, 2 Hz run, 5 Hz fault |

### Required rework

The EVM was laid out for other LaunchPads. On the F280049C two of its
signals land on the wrong pins:

1. **VSENVM:** EVM J3 pin 3 lands on LaunchPad J1.2, a PGA ground, not an
   ADC input. Isolate EVM J3.3 from J1.2 and EVM J3.18 from J3.29, then wire
   **EVM J3.3 → LaunchPad J3.29 (ADCINA9)**.
2. **ENABLE:** EVM J3 pin 9 lands on LaunchPad J1.5, which is not connected.
   Wire **EVM J3.9 → LaunchPad J1.9 (GPIO37)**.

Use a stacking header with the affected pins removed or bent out, rather
than cutting traces. Without rework 2 the driver never wakes up and the
firmware reports a driver fault (bit 0x10).

### What the firmware does with the DRV8323RS

At boot it raises ENABLE, writes 6x PWM mode, the current-amplifier gain
(`DRV_CSA_GAIN`) and bidirectional sensing (VREF/2 bias), clears faults and
reads the registers back. If the read-back does not match, the gate-driver
fault stays set and the converter will not start. Then it holds CAL high,
averages 2048 samples of ISENA for the zero-current offset, and only then
lets the application run (`board_read()` returns false until done).

In the background loop it reads the driver's fault registers into
`g_drv_fault1` / `g_drv_fault2` (the last non-zero values stay in
`g_drv_fault1_last` / `g_drv_fault2_last`) and clears latched driver faults
while the switches are off.

The EVM measures current with low-side shunts, so a reading is only valid
while the low-side FET conducts. The ADC samples at the counter valley, the
middle of that interval, and `DUTY_MAX` is 0.90 on this board so the
interval is never shorter than 5 µs.

The register bit fields and the SPI clock mode come from the DRV8323
datasheet, not from a test on hardware. Check `g_drv_config_ok` first. If
it is false, scope SCLK/SDI/SDO/nSCS; `SPI_PROT_POL0PHA1` in
`src/hal/drv8323.c` is the other mode to try.

### Values to confirm on your board

| `config.h` | Default | How to confirm |
|---|---|---|
| `DRV_SHUNT_OHM` | 0.007 | Shunts marked "R007"; check the EVM schematic |
| `DRV_CSA_GAIN` | 10 | Written over SPI; 5/10/20/40 V/V |
| `ISENSE_SIGN` | +1 | Open loop with a resistive load: `g_meas.i_l` must be positive when current flows out of OUTA into the load. If negative, set −1 |
| `SENSE_CH2_SCALE` | 20 (**placeholder**) | Apply a known supply, read the ADC pin voltage (or `g_meas.v_in`), set scale = Vsupply / Vpin |
| `SENSE_CH0_*` | buck 10, inverter 40 / 1.65 V | Your own divider or differential amplifier on J7.63 |

The board is rated 6–54 V. `config.h` caps every input over-voltage trip
at 54 V and uses a 42 V nominal DC link for the inverter on this board.

## Hardware: LAUNCHXL-F28379D (your own power stage)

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
low or floating (the MCU is in reset or unprogrammed). A wiring diagram
for a DRV8305EVM power stage is in
[`docs/connection_map_f28379d_drv8305.pdf`](docs/connection_map_f28379d_drv8305.pdf).

## Build

You need [Code Composer Studio](https://www.ti.com/tool/CCSTUDIO) (which
includes the C2000 compiler) and
[C2000Ware](https://www.ti.com/tool/C2000WARE) (also on GitHub as
[TexasInstruments/c2000ware-core-sdk](https://github.com/TexasInstruments/c2000ware-core-sdk)).

### Command line

```bash
make BOARD=f280049c APP=buck MODE=open C2000WARE=~/ti/C2000Ware_<version> CG_TOOL_ROOT=~/ti/ccs/tools/compiler/ti-cgt-c2000_<version>
```

```bash
make BOARD=f28379d APP=inverter MODE=closed MEM=ram C2000WARE=... CG_TOOL_ROOT=...
```

| Variable | Values | Default |
|---|---|---|
| `BOARD` | `f28379d`, `f280049c` | `f28379d` |
| `APP` | `buck`, `inverter` | `buck` |
| `MODE` | `open`, `closed` (both apps) | `open` |
| `MEM` | `flash`, `ram` | `flash` |

Output: `build/<board>_<app>_<mode>_<mem>/launchpad_power_<app>.out`.
`MEM=flash` runs standalone after reset. The ISR and control code are copied
to RAM at boot (`.TI.ramfunc`). `MEM=ram` is faster to iterate with under
the debugger.

### Code Composer Studio

1. *File → New → Project → C/C++ → Makefile Project with Existing Code*,
   select this folder, toolchain *none*.
2. In *Project → Properties → C/C++ Build*, set the build command to
   `make BOARD=f280049c APP=buck C2000WARE=... CG_TOOL_ROOT=${CG_TOOL_ROOT}`.
3. Create a target configuration for the LaunchPad's on-board probe:
   *XDS110 USB Debug Probe* + *TMS320F280049C*, or *XDS100v2* +
   *TMS320F28379D*.
4. Launch the target configuration, connect to the CPU (`C28xx_CPU1` on the
   F28379D), and load the `.out` file.

UniFlash can also program the flash build.

## Bring-up

1. **No power stage / no supply.** Flash the board. Check the PWM pins with
   a scope: with `g_cmd.enable = 0`, all outputs must stay low. Check the
   ADC readings in `g_meas` against known voltages; fix `SENSE_*` and
   `ADC_VREF_V` in `config.h` until they match.
   *DRV8323RS:* power the EVM from a current-limited supply (e.g. 12 V,
   0.2 A), no load. Check `g_drv_config_ok = 1`, `g_isense_offset_v` close
   to 1.65 V and `g_drv_fault1 = 0`. Calibrate `SENSE_CH2_SCALE` now.
2. **Dead band and polarity.** No load, low supply voltage, `enable = 1`.
   Scope the gate signals or the switch node; check complementary switching
   with `DEADBAND_NS` gaps.
3. **Low voltage, open loop** (`MODE=open`, the default), with a resistive
   load and a current-limited supply. Lower the protection thresholds. Check
   `ISENSE_SIGN` here.
4. **Closed loop** (`MODE=closed`), then nominal voltage and load steps.
   Watch `g_log_ref` and `g_log_meas` in CCS (*Tools → Graph → Single
   Time*, 400 samples, float).

**Debugger use:** the ePWM keeps running when the CPU halts
(`EPWM_EMULATION_FREE_RUN`). With the control loop stopped, the last duty
cycle stays applied. Don't halt or set breakpoints while the power stage is
energized. The Expressions window updates in real time without halting.

| Variable | Meaning |
|---|---|
| `g_cmd.enable` | 1 = run, 0 = stop / clear fault |
| `g_cmd.ref` | Buck output voltage [V], or inverter AC peak voltage [V] |
| `g_status.state` | 0 idle, 1 run, 2 fault |
| `g_status.fault` | Bits: 0x1 OCP, 0x2 OVP, 0x4 input UV, 0x8 input OV, 0x10 gate driver |
| `g_meas` | Latest Vout/vC, iL, Vin/Vdc, driver-fault flag |
| `g_overruns` | Number of times the ISR took longer than one PWM period |
| `g_log_div` | Log every Nth sample into `g_log_ref` / `g_log_meas` |
| `g_drv_*`, `g_isense_offset_v` | DRV8323RS only: see above |

## Configuration

Everything hardware-specific is in [`src/config.h`](src/config.h): PWM
frequency, dead band, duty limits, ADC reference and per-channel
scale/offset (per board), power-stage L and C, loop bandwidths and gains,
and protection thresholds. Set `BUCK_L_H` / `INV_L_H` to the inductance
**at operating current**. The simulated gain margins assume the real L and
C are within ±50 % of the configured values.

## Tests

```bash
make test
```

Runs on any PC with gcc or clang (no TI tools). The simulation is built
four times: open and closed loop, for each board's configuration.

* **`test/test_ctrl.c`**: PI anti-windup, PR gain at f0 / 3·f0 and zero DC
  gain, ramp, phase accumulator, low-pass filter.
* **`test/sim.c`**: the real `app_buck.c` / `app_inverter.c` with an
  averaged LC plant (RK4), including the one-period PWM delay:
  * soft start, regulation, load and input steps
  * short circuit (OCP trip, or current limit in closed loop)
  * fault latching and restart, input under-voltage
  * gate-driver fault: trips, and no restart while it persists
  * robustness: L and C at 50 % and 150 % of design, at rated load and no
    load

`make -C test csv` writes waveforms to `test/out/<build>/*.csv`.

`tools/check_firmware_syntax.sh <C2000Ware>` checks both hardware layers
against the real DriverLib headers using gcc (names, types, argument
counts). CI runs both. CI doesn't run the TI compiler, so build with CCS
before first use.

## Limitations / next steps

* **Protection is in software**, with up to one PWM period (50 µs) of
  latency. For real hardware, add a hardware trip: CMPSS comparators → ePWM
  X-BAR → trip zone. The DRV8323RS also has its own VDS and shunt
  overcurrent protection (OCP control register; left at its defaults).
* nFAULT is sampled by the ADC, once per PWM period. For a faster response,
  move it to GPIO35 (EVM J3.15 → LaunchPad J1.10) and route it to a trip
  zone through the input X-BAR.
* The simulation uses an averaged model: no switching ripple, dead-time
  distortion, ADC quantization or sensor noise. Expect to re-tune on
  hardware.
* The control law runs on the main CPU. The CLA is unused.

## Layout

```
src/
  config.h                         all build-time parameters
  main.c                           init, control ISR, debugger variables, data log
  hal/board.h                      hardware-layer interface
  hal/board_f28379d.c              F28379D: ePWM, ADC, GPIO, interrupts
  hal/board_f280049c_drv8323rs.c   F280049C + BOOSTXL-DRV8323RS
  hal/drv8323.c                    DRV8323RS SPI driver
  app/app_buck.c                   buck state machine, open loop / cascaded PI
  app/app_inverter.c               inverter state machine, SPWM / PR control
  control/ctrl.c                   PI, PR, ramp, phase accumulator, LPF (portable C)
docs/                              pin map, connection diagrams
test/                              host unit tests and closed-loop simulation
tools/                             firmware syntax check against C2000Ware headers
```

## License

MIT, see [LICENSE](LICENSE). C2000Ware and DriverLib are TI's and are not
included here; they are used under TI's license.
