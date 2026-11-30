# Fixed-step jump simulation core (PHYS-01)

PHYS-01 adds a headless 120 Hz jump driver with an explicit state machine, immutable snapshots, render interpolation, per-tick input recording and state transition events. It lives in `sim/physics/` and uses only `ski::sim` and GLM; it does not require SDL, Vulkan, a window or a GPU.

This task establishes timing and lifecycle contracts. Its simple inrun pacing, takeoff velocity, ballistic flight and landing dwell are deliberately transitional kinematics. PHYS-02 through PHYS-05 will replace those local rules with inrun acceleration, takeoff control, aerodynamics and evaluated landing/outrun physics without changing the fixed-step driver API.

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

The selected gate sets the initial inrun arc position. It does not directly set a takeoff velocity. `JumpConfig` contains only the transitional pacing, velocity and dwell parameters needed by the current kinematics.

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

Arguments are hill path, render-frame rate and duration in seconds. The CLI prints every state transition and a final result containing state, tick, time, position, input count and calibrated distance. It returns zero only for `Finished`.

All three commands produce the same final K60 result:

```text
result=Finished tick=836 time=6.966667 position=(55.945961,-25.466346,0.000000) inputs=836 distance=61.051068
```

A different hill can be supplied, for example `data/hills/zakopane.json` with a 12-second run.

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
