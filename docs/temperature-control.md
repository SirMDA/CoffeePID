# Temperature control: how it was developed and why it looks the way it does

This document explains the temperature control of CoffeePID on a Gaggia Classic: what the boiler does, which controllers were considered and tried, how they compare, and what ended up in the firmware. All recordings, the simulation and the scripts behind the numbers are in [`control-study/`](control-study/), so every figure can be reproduced (see [Reproducing the results](#reproducing-the-results)).

## Summary

- The sensor sits on the outside of the boiler, close to the heater. Measured on the machine, it overstates every heater pulse about three times: one second of full power shows as +1.7 °C after 17 seconds, of which +0.6 °C are left after a minute.
- A controller that only looks at the sensor value therefore reacts to the echo of its own heating. On the machine, a PID controller either swings (±0.7 °C with sharper gains) or is too slow for a brew, and it overshoots to 99 °C when waking up from standby at 88 °C.
- The firmware now uses an observer based state controller: a small model of the boiler runs along with the real one, is corrected with every reading, and the heater power is calculated from the estimated state.
- Measured on the machine, idle is 94.96 to 95.03 °C, a brew dips to about 94.0 °C (PID: 93.3 °C) without swinging, and a restart at 92 °C reaches the target without overshoot.
- The dip during a brew can only be reduced a little by any controller, because the sensor sees nothing for the first 2 to 3 seconds. A signal from the pump would be needed for more.

## The system

| Part | Details |
|---|---|
| Machine | Gaggia Classic, small boiler with the heater in its wall |
| Sensor | PT1000 on a MAX31865, mounted in place of the brew thermostat, resolution about 0.03 °C |
| Actuator | Solid state relay, on or off, shortest pulse 200 ms |
| Controller | ESP8266, one temperature reading about every 150 ms |
| Target | 95 °C at the sensor |

Three properties make this harder than it looks:

1. **Dead time.** The heater power needs seconds to reach the sensor.
2. **One sensor, in an unfortunate place.** It measures the boiler wall next to the heater, not the water.
3. **Unknown disturbance.** The controller has no signal from the pump, so a brew is only visible by its effect on the temperature.

## Measuring the boiler

Instead of assuming a model, the response of the sensor to the heater was estimated from recordings of the machine in normal operation.

**Method.** The firmware records temperature and relay state every 250 ms. From the idle parts of six recordings (2053 seconds in total, with different controllers and therefore different heating patterns) the change of the temperature per second was written as a weighted sum of the heater power of the last 60 seconds, plus a constant for the heat loss and a term for its dependence on the temperature. The 60 weights were found by regularised least squares ([`fir.cpp`](control-study/sim/fir.cpp)). This is a finite impulse response model; it needs no assumption about the structure of the boiler.

**Quality.** The model explains the incline of the temperature with an error of 0.039 °C/s (rms), against 0.145 °C/s in the data, so about 93 % of the variance.

**Result.**

![Sensor after one second of full heater power](control-study/img/response.svg)

- Nothing happens for 2 to 3 seconds.
- The sensor peaks at +1.7 °C after 17 seconds.
- Then it falls again while the heat spreads into the water. After 60 seconds +0.6 °C are left, still falling slightly.
- The idling machine loses 0.027 °C/s at 95 °C, which matches the 4 to 5 % heater duty seen in idle.

So the sensor shows about three times more in the short run than what stays. This one curve explains the swinging of the PID controller (period about 22 seconds) and the overshoot after standby.

**A brew.** With the response known, the cooling by a brew can be separated from the effect of the heater ([`dist.cpp`](control-study/sim/dist.cpp)). On a recording of a 25 second brew it is one smooth hump that keeps growing until about 10 seconds after the pump stops. The two dips that show up in the temperature during a brew with the PID controller are produced by the controller, not by the water.

## Controllers that were considered

| Controller | Idea | Assessment for this machine |
|---|---|---|
| On/off with hysteresis | On below, off above the target | Basically the stock thermostat. Swings by several degrees because of the dead time. |
| PID, also with scheduled gains | Reacts to error, its sum and its trend | Calm only with low gains, which are too slow for a brew. Tried, see below. |
| Smith predictor, internal model control | Removes the dead time with a model | Suitable. Tried as a prediction on the measured response, see below. |
| State controller with observer | Estimates the state of the boiler from the sensor and controls that | Suitable, also estimates the load. This is the final controller. |
| Model predictive control | Plans the heater power ahead | Suitable, but only in a very reduced form on an ESP8266. The one step version tried below belongs here. |
| Feed forward from the pump | Heats as soon as the pump runs | The only way to act before the sensor sees a brew. Needs a pump signal, which the hardware does not have. |
| Iterative learning control | Learns the heating pattern from brew to brew | Needs the start of the brew as well. |
| Cascade control | Fast inner and slow outer loop | Needs a second sensor. |
| Fuzzy logic, neural networks | Rules instead of a model | No advantage here: the boiler can be measured well, and a model is more accurate and easier to check. |

Background: Ziegler and Nichols (1942) and Åström and Hägglund, *Advanced PID Control* (2006) for PID control and its limits with dead time; Smith, "Closer control of loops with dead time" (1957) for the predictor; Luenberger, "Observing the state of a linear system" (1964) for the observer.

## Implementations that were tried

In the order they were tried on the machine:

1. **Pulse and wait** (the original firmware). Heats in fixed pulses and waits. On the machine it overshot during heat up and then stayed below the target, also during brews.
2. **PID controller** with gains 0.09 / 0.002 / 0.6 (per °C, per °C·s, per °C/s), full power far below the target and the relay driven in short pulses so the mean power is right. Calm in idle most of the time, but close to its stability limit: it built up to ±0.2 °C at times and overshoots to 99.3 °C after standby. Code: [`control-study/sim/pid_reference/`](control-study/sim/pid_reference/).
3. **PID with extra power during a brew.** A brew was detected from the temperature drop and answered with extra heater power. Abandoned: the detection was unreliable (missed brews, false positives after a flush), and the extra power made the sensor swing between 93.3 and 97.6 °C during one brew.
4. **PID with sharper gains** (0.13 / 0.002 / 0.8). No smaller dip during a brew, but a permanent swing of ±0.7 °C in idle.
5. **Prediction with load estimate** (simulation only). Uses the measured response directly: predicts where the temperature will be in 12 seconds given the past heater power and an estimated load, and chooses the power that brings it to the target.
6. **Observer based state controller.** The final controller, described [below](#the-final-controller).

## Comparison

### Method

The controllers were compared in a closed loop simulation on the measured response ([`sim.cpp`](control-study/sim/sim.cpp)). The PID controller and the final controller run in the simulation as the exact firmware code, including the pulse driving of the relay, the reading interval of 150 ms and the resolution of the sensor.

Three scenarios:

- **Idle:** 180 seconds at the target.
- **Brew:** the cooling extracted from a real brew. It was scaled by 0.55 so that the simulated PID controller shows the dip measured on the machine (93.3 °C). The brew results are therefore meaningful relative to each other, not as absolute predictions.
- **Wake up:** start at 88 °C with a boiler at rest, as after standby.

Each scenario was also run on four deviating boilers (heater 30 % weaker or 40 % stronger, response 30 % slower or 20 % faster), because a controller tuned on a model must not depend on that model being exact.

### Does the simulation match the machine?

| | Simulation | Machine |
|---|---|---|
| PID, wake up at 88 °C, peak | 99.4 °C | 99.3 °C |
| PID sharper gains, idle | 94.69 to 95.43 °C, period 26 s | 94.55 to 95.93 °C, period 22 s |
| PID, idle | 94.96 to 95.03 °C | 94.93 to 95.10 °C, at times 94.8 to 95.2 °C |

![Wake up from standby](control-study/img/wake-up.svg)

The dashed line is a measurement, the solid grey line the simulation of the same controller. The simulation reproduces the overshoot well. It underestimates the swing of the sharper PID gains somewhat, so it is slightly optimistic about stability.

### Results of the simulation

Measured boiler:

| | PID | PID sharper | Prediction | Observer (final) |
|---|---|---|---|---|
| Idle | 94.96 to 95.03 | 94.69 to 95.43 | 94.95 to 95.05 | 94.98 to 95.07 |
| Brew, lowest | 93.31 | 93.29 | 94.25 | 93.67 |
| Brew, highest | 95.64 | 95.94 | 96.78 | 95.63 |
| Mean deviation from 45 s after the brew starts | 0.31 | 0.40 | 0.17 | 0.14 |
| Wake up, peak | 99.4 | 99.9 | 95.2 | 95.1 |
| Wake up, 94.5 °C reached after | 12 s | 12 s | 17 s | 36 s |

All temperatures in °C.

Deviating boilers, idle range and peak after wake up:

| Boiler | PID | Prediction | Observer (final) |
|---|---|---|---|
| Heater 30 % weaker | 94.94 to 95.02 / 96.8 | 94.97 to 95.02 / 95.7 | 95.01 to 95.10 / 95.1 |
| Heater 40 % stronger | 94.69 to 95.36 / 102.8 | 94.89 to 95.13 / 96.5 | 95.01 to 95.08 / 95.3 |
| 30 % slower | 94.66 to 95.34 / 102.2 | 94.92 to 95.09 / 98.2 | 94.98 to 95.08 / 96.2 |
| 20 % faster | 94.96 to 95.02 / 97.8 | 94.91 to 95.09 / 95.6 | 94.97 to 95.10 / 95.1 |

![The same brew load in the simulation](control-study/img/brew-simulated.svg)

Reading the results:

- **PID** starts to swing as soon as the boiler is somewhat stronger or slower than measured, which is what was seen on the machine.
- **Prediction with load estimate** has the smallest dip, but assumes that the load of a brew continues. When the pump stops, the heat already on its way overshoots to almost 97 °C.
- **The observer based controller** is the most even: calm on all boilers, no overshoot after standby, a slightly smaller dip than PID and the calmest recovery. Its price is a slower wake up (36 instead of 12 seconds to 94.5 °C).

The complete tables for all controllers and boilers are written to `control-study/results/` by the script below.

### Results on the machine

![Idle on the machine](control-study/img/idle-measured.svg)

![A brew on the machine](control-study/img/brew-measured.svg)

| | PID | PID sharper | Observer (final) |
|---|---|---|---|
| Idle | 94.93 to 95.10 °C | 94.55 to 95.93 °C | 94.96 to 95.03 °C |
| Brew, lowest | 93.3 °C | 93.3 °C | 94.0 °C |
| Brew, highest afterwards | 95.5 °C | 96.5 °C | 95.3 °C |

These are single brews, not repeated measurements, and they differ in duration and amount (25 to 30 seconds). The brew with the final controller was pulled about four minutes after a restart of the controller, so the machine was not fully settled; an earlier brew with the same controller before the last adjustment dipped to 93.75 °C. The direction is clear, the exact size of the improvement is not.

## The final controller

Code: [`heatercontrol.h`](../heatercontrol.h) and [`heatercontrol.cpp`](../heatercontrol.cpp).

### Boiler model

Three temperatures and a dead time, calculated in steps of 150 ms:

```
heater' = a · power(t − L) − k1 · (heater − sensor)
sensor' = k2 · (heater − sensor) − k3 · (sensor − water) + load
water'  = k4 · (sensor − water)
```

| Parameter | Value | Meaning |
|---|---|---|
| a | 15.04 °C/s | rise of the heater at full power |
| k1, k2 | 0.0727, 0.02 1/s | heat flow heater to sensor, seen from each side |
| k3, k4 | 0.0627, 0.01 1/s | heat flow sensor to water, seen from each side |
| L | 3.9 s | dead time |

The parameters were fitted to the measured response (error 0.02 °C/s per one second bin). `load` stands for everything the model does not know: the heat loss, the cold water of a brew, and the mismatch of the model itself. The three temperatures are states of a fitted model. They are useful for control, but they are not measurements of the real heater or water temperature.

### Observer

With every reading the model is moved towards the measurement (a Luenberger observer):

```
deviation = reading − sensor
heater += 0.69 · deviation · dt      sensor += 0.96 · deviation · dt
water  += 0.09 · deviation · dt      load   += 0.51 · deviation · dt
```

The model is fed with the power that was really applied by the relay, not the power that was asked for. So the estimate stays right while the heater is blocked, for example in standby or above the temperature limit.

### Control law

The model is first run forward over the dead time with the power already on its way. From that predicted state:

```
power = hold_power
      + 0.070 · (heater_target − heater)
      + 0.142 · (target − sensor)
      + 0.226 · (target − water)
```

`hold_power` and `heater_target` are the power and heater temperature that hold the target against the estimated load. The relay turns the power into pulses of at least 200 ms with the right mean.

### Additions

- **Slow correction of the target** (0.01 °C per °C and second, only within 0.5 °C of the target). The model does not match the boiler exactly, which left the sensor 0.1 to 0.15 °C above the target on the machine. With the correction, idle is at 95.0 °C.
- **Fading out the water term above the target.** After a brew the estimated water can stay below the target for a while; the controller does not heat for that while the sensor is above the target. In the simulation this makes no measurable difference, it is a safeguard.
- **Full power** more than 15 °C below the target, and in steam mode below the steam temperature.
- **Unchanged safety limits** outside of the controller: heater off above target + 3 °C, and without a recent valid reading.

### How the gains were chosen

The seven gains of observer and control law were found by a random search in the simulation. The cost added up, over the measured boiler and the four deviating boilers: the idle range, the dip and the overshoot of the brew, the deviation afterwards, the overshoot after wake up and the time to reach the target, with the worst boiler weighted extra. The gains are therefore a compromise for all five boilers, not the optimum for the measured one.

## Limits and open points

- **The dip during a brew.** The sensor sees nothing for 2 to 3 seconds and the heat needs further seconds to arrive, while the load of a brew rises within seconds. In the simulation the smallest dip was 0.75 °C, and the controller that reached it overshot to almost 97 °C afterwards. Reducing it further needs information the controller does not have: a signal from the pump, or a second sensor.
- **After a brew** the sensor stays 0.2 to 0.3 °C above the target for about 80 seconds. It appears with every controller in the simulation. The likely reason is that the heater pulses of the brew are still overstated at the sensor, as the measured response predicts.
- **Not tested on the machine with the final controller:** wake up from standby (only a restart at 92 °C), steam mode and the return from it, and a cold start. The simulation does not model the cold machine soaking up heat, so a real heat up takes longer than simulated. The model is fitted around 95 °C and does not describe the boiler at steam temperature.
- **The simulation is somewhat optimistic**, because the controller was tuned on the same measured response it is tested on. The deviating boilers reduce this, they do not remove it.
- **Brew timer.** Detecting a brew from the temperature was built and removed again, as it stayed unreliable. With the final controller the estimated load rises clearly when a brew starts, so the start could probably be detected. The end cannot: the estimate takes about two minutes to settle. This was looked at on two brews only and is not implemented.
- **Other machines.** The model belongs to this machine and sensor position. With another boiler or sensor position the response has to be measured again; the recordings needed for that come from the chart page (CSV export).

## Reproducing the results

Needs a C++17 compiler and python3 (standard library only):

```bash
docs/control-study/sim/run.sh
```

The script estimates the response from the recordings, extracts the load of the brew, builds the simulation once per controller, writes the tables and time series to `control-study/results/` (not part of the repository) and draws the figures to `control-study/img/`.

| Path | Content |
|---|---|
| `control-study/data/*.csv` | Recordings of the machine (history export, 250 ms). Older files have a fourth column from the removed brew detection. |
| `control-study/data/control_log.txt` | Inner values of the final controller during two brews, one line per second from `/ajax_get_control`: uptime ms, temperature, power, estimated load, heater, sensor, water |
| `control-study/sim/fir.cpp` | Estimates the response of the sensor to the heater |
| `control-study/sim/dist.cpp` | Extracts the load of a brew from a recording |
| `control-study/sim/sim.cpp` | Closed loop simulation |
| `control-study/sim/pid_reference/` | The former PID controller, for the comparison only |
| `control-study/sim/plot.py` | Draws the figures |

Which recording is which:

| File | Controller | Content |
|---|---|---|
| `shot2.csv` | PID | idle, standby, wake up at 88 °C, brew |
| `shot3.csv` | PID with extra power during a brew | wake up at 79 °C, brew |
| `shot4.csv`, `shot5.csv` | PID | idle, flush, brew |
| `idle_kp13.csv`, `last10.csv` | PID with sharper gains | restart and idle; idle, brew, steam mode |
| `obs_shot1.csv` | Observer, before the slow correction | idle, flush, brew |
| `control_log.txt` | Observer | first part before, second part with the slow correction: idle, flush, brew |
