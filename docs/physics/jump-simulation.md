# Fixed-step jump simulation and inrun physics

PHYS-01 adds a headless 120 Hz jump driver with an explicit state machine, immutable snapshots, render interpolation, per-tick input recording and state transition events. It lives in `sim/physics/` and uses only `ski::sim` and GLM; it does not require SDL, Vulkan, a window or a GPU.

PHYS-02 computes speed along the inrun and carries the skier across the lip. The airborne model currently applies gravity. Takeoff control, aerodynamic flight and landing evaluation belong to PHYS-03 through PHYS-05.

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

## Immutable snapshots and interpolation

Each active tick publishes a new `JumpSnapshot` with tick, simulation time, state, position, velocity, pitch and balance. All fields are `const`; tests enforce this at compile time. The simulation retains only the two newest snapshots.

`interpolated(alpha)` clamps alpha to 0–1 and returns a new immutable value between those states. It never changes the authoritative current tick. Position, velocity, time, pitch and balance are interpolated; the state and tick identify the newest fixed state.

## Input recording

Every active fixed tick appends `TickInput` with its tick number, state at the beginning of the tick and complete `JumpInput` value. The current structure contains start, telemark, cancel, pitch and lateral balance. A render frame that produces several physics ticks records each tick separately, so replay code does not have to reconstruct input from frame rates.

`input_log()` and `events()` return const views owned by the simulation. `profile()` exposes the same hill profile used for takeoff geometry, swept landing contact and calibrated distance reporting.

## Command-line verification

The `tools` directory is built in both full and headless configurations. Run from the repository root:

```powershell
.\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\test_hill.json 30 10
.\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\test_hill.json 60 10
.\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\test_hill.json 144 10
```

Arguments are hill path, render-frame rate, duration in seconds and an optional gate number (default 1). The CLI prints the selected gate and, after crossing the lip, the measured speed in km/h. A completed jump returns exit code zero. The three K60 runs above finish at tick 918 with a lip speed of 58.865517 km/h.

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
