# Fixed-step jump simulation, inrun and takeoff

PHYS-01 adds a headless 120 Hz jump driver with an explicit state machine, immutable snapshots, render interpolation, per-tick input recording and state transition events. It lives in `sim/physics/` and uses only `ski::sim` and GLM; it does not require SDL, Vulkan, a window or a GPU.

PHYS-02 computes speed along the inrun and carries the skier across the lip. PHYS-03 adds a player-timed takeoff impulse and an articulated jumper. The airborne model currently applies gravity. Aerodynamics and landing evaluation belong to PHYS-04 and PHYS-05.

## Basic use

```cpp
const auto definition = ski::sim::hill::load_hill("data/hills/test_hill.json");
ski::sim::physics::JumpSimulation simulation(definition);

const ski::sim::physics::JumpInput input{.start = true};
simulation.advance_frame(1.0 / 60.0, input);

const auto render_state = simulation.interpolated(
    simulation.interpolation_alpha());
```

`fixed_dt` is exactly `1.0 / 120.0`. `advance_frame` clamps finite frame time to the inclusive range 0–0.25 seconds before adding it to the accumulator. Negative finite durations contribute no time; NaN and infinity are rejected with `std::invalid_argument`. A small floating-point allowance prevents a nominal whole tick at a frame-rate boundary from being lost.

`advance_tick` is available for deterministic tools and tests. Terminal states do not advance the tick or append new input samples.

## State machine and events

The normal path is:

```text
OnGate → Inrun → Takeoff → Flight → Landing → Outrun → Finished
```

`Fall` and `Cancelled` are also terminal. Cancellation can be requested on any active tick. The provisional landing rule uses extreme lateral balance to enter `Fall`; PHYS-05 will replace this with the actual landing evaluation.

Every transition appends separate `Exit` and `Enter` records containing tick, source state and destination state. The initial `Enter OnGate` event is recorded at tick zero. `events()` exposes the complete ordered history.

## Inrun and lip crossing (PHYS-02)

The skier starts at rest at the selected gate's arc-length station `sInrunMeters`. Each 120 Hz tick samples the local slope. For downhill angle α, speed v and step h, the integration is

```text
drag = 0.5 × airDensity × dragAreaM2 × v²
a = g × (sin α − skiFriction × cos α) − drag / massKg
v_next = max(0, v + a × h)
s_next = s + v_next × h
```

The position comes from the hill's arc-length map. World velocity follows the local tangent. A flat or friction-dominated gate can hold the skier at rest. The defaults assume still air, gravity of 9.81 m/s², air density of 1.225 kg/m³, total moving mass of 75 kg, sliding friction of 0.03 and effective drag area of 0.20 m². These are simulation defaults pending PHYS-07 calibration.

When a step reaches the lip, the simulation solves `remaining = (v + a × t) × t` for the time spent on the track. It records `lip_speed_kmh()` at the lip, carries the tangent velocity into the air and applies gravity for the rest of the tick. The `Takeoff` event identifies the crossing tick. Its end-of-tick snapshot can already be past the lip. The speed reading stays available through landing and is empty before the crossing.

## Timing the takeoff (PHYS-03)

Start the desktop app with `--easy` or `--hard` to play. Press Space to leave the gate, release it and press it again to take off. R returns the athlete to the gate. The side camera follows the athlete and C switches to the free camera. Easy mode shows an approach notice, a takeoff prompt in the title and green skis during the timing window. Hard mode uses the same athlete and equations and hides the timing cues. Running without a mode opens the hill viewer.

The first rising edge of `JumpInput::takeoff` during the inrun is recorded at the beginning of its fixed tick. Holding it through the start gives no impulse. The cue estimates the remaining time from track length and current speed. At the lip, the solver uses the actual fractional crossing time to grade the recorded press. Positive error means late. The ideal press leads the lip by 120 ms and the effective window spans 240 ms. A press outside that window yields zero impulse. Once airborne, the skier can no longer push against the table.

```text
error   = press time − (lip time − 0.120 s)
quality = max(0, 1 − abs(error) / 0.120 s)
impulse = (180 + 1.1 × takeoffSkill) × quality  [N·s]
Δv      = table unit normal × impulse / massKg
```

The tunable skill rating ranges from 0 to 100 and defaults to 70. The impulse changes velocity at the lip and the existing integrator advances position through the rest of the tick. The recorded lip speed is measured immediately before the push. `takeoff_result()` exposes the signed timing error and impulse for the recorded attempt.

The render pose follows the simulated ski contact point. At each fixed tick it updates leg extension, ski pitch and the half-angle between each ski and the centreline. The renderer interpolates those values and builds a connected figure with fixed-length shins, thighs, arms, torso, boots, helmet and two 2.45 m skis. A press near the lip starts leg extension. The skis open into a V in flight and close after contact.

To reproduce the timing comparison on gate 14 in Zakopane, run the three commands at the same frame rate. The CLI samples the estimated time at each render frame to schedule its simulated button press. At 120 FPS it can issue one input per physics tick.

```powershell
foreach ($timing in 'coast','ideal','late') {
    .\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\zakopane.json 120 18 14 $timing | Select-Object -Last 1
}
```

| Input | Timing error | Impulse | Landing distance |
| --- | ---: | ---: | ---: |
| Coast | — | 0 N·s | 25.77 m |
| Ideal target | +3.16 ms | 250.24 N·s | 54.79 m |
| Late target | +103.16 ms | 36.07 N·s | 28.74 m |

All three runs reach the lip at 89.708 km/h. Distances reflect the current gravity-only flight model.

## Immutable snapshots and interpolation

Each active tick publishes a new `JumpSnapshot` with tick, simulation time, state, position, velocity, pitch and balance. All fields are `const`; tests enforce this at compile time. The simulation retains only the two newest snapshots.

`interpolated(alpha)` clamps alpha to 0–1 and returns a new immutable value between those states. It never changes the authoritative current tick. Position, velocity, time, pitch and balance are interpolated; the state and tick identify the newest fixed state.

## Input recording

Every active fixed tick appends `TickInput` with its tick number, state at the beginning of the tick and complete `JumpInput` value. The current structure contains start, takeoff, telemark, cancel, pitch and lateral balance. A render frame that produces several physics ticks records each tick separately, so replay code does not have to reconstruct input from frame rates.

`input_log()` and `events()` return const views owned by the simulation. `profile()` exposes the same hill profile used for takeoff geometry, swept landing contact and calibrated distance reporting.

## Command-line verification

The `tools` directory is built in both full and headless configurations. Run from the repository root:

```powershell
.\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\test_hill.json 30 10
.\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\test_hill.json 60 10
.\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\test_hill.json 144 10
```

Arguments are hill path, render-frame rate, duration in seconds and an optional gate number (default 1), followed by an optional takeoff input (`coast`, `ideal` or `late`). The CLI prints the selected gate and, after crossing the lip, the measured speed in km/h. A completed jump returns exit code zero. The three K60 runs above finish at tick 918 with a lip speed of 58.865517 km/h.

To compare adjacent gates on the Zakopane winter profile, run from the repository root.

```powershell
foreach ($gate in 13,14,15) {
    .\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\zakopane.json 60 12 $gate | Select-Object -Last 1
}
```

With the default coefficients, the three runs produce 89.335, 89.708 and 90.078 km/h respectively. These are simulation results. The distances printed after landing use the provisional ballistic flight model.

## Automated coverage

The PHYS-01 Catch2 cases verify:

- negative, clamped and non-finite frame durations;
- one input record per active tick with exact values;
- identical final tick, time, position and complete event history for 30, 60 and 144 FPS;
- the complete normal state sequence, including terminal `Finished`;
- midpoint and clamped snapshot interpolation;
- compile-time immutability of snapshot fields;
- no tick or event advancement after `Fall`, `Cancelled` or `Finished`;
- a real `ski_jump_cli` smoke run in both full and headless CTest configurations.

PHYS-02 tests compare the integrated speed and position on a constant grade with an independently calculated sequence of 120 updates. A short inrun forces a crossing partway through a tick and checks both velocity components and the displacement in the air. Further cases cover all 34 Zakopane gates, an athlete held at rest by friction, invalid physical parameters and identical lip speeds at 30, 60 and 144 FPS.
