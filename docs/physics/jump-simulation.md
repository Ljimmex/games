# Fixed-step jump simulation

PHYS-01 adds a headless 120 Hz jump driver with an explicit state machine, immutable snapshots, render interpolation, per-tick input recording and state transition events. It lives in `sim/physics/` and uses only `ski::sim` and GLM; it does not require SDL, Vulkan, a window or a GPU.

PHYS-02 computes speed along the inrun and carries the skier across the lip. PHYS-03 adds a player-timed takeoff impulse and an articulated jumper. PHYS-04 integrates lift, drag and gravity from departure through landing contact. PHYS-05 covers landing evaluation.

## Basic use

```cpp
const auto definition = ski::sim::hill::load_hill("data/hills/test_hill.json");
ski::sim::physics::JumpSimulation simulation(definition);

const ski::sim::physics::JumpInput input{.start = true};
simulation.advance_frame(1.0 / 60.0, input);

const auto render_state = simulation.interpolated(
    simulation.interpolation_alpha());
```

`fixed_dt` is exactly `1.0 / 120.0`. `advance_frame` clamps finite frame time to the inclusive range 0–0.25 seconds before adding it to the accumulator and has an explicit budget of 30 fixed substeps per call. `AppLoop::TimingConfig::max_substeps` applies the same budget to the SDL loop. Negative finite durations contribute no time; NaN and infinity are rejected with `std::invalid_argument`. A small floating-point allowance prevents a nominal whole tick at a frame-rate boundary from being lost.

`advance_tick` is available for deterministic tools and tests. `Finished` and `Cancelled` do not advance the tick or append new input samples. A fall continues advancing until `fall_settled()` reports that both motion and the settling pose have stopped.

## State machine and events

The normal path is:

```text
OnGate → Inrun → Takeoff → Flight → Landing → Outrun → Finished
```

`Fall` and `Cancelled` are also terminal. Cancellation can be requested on any active tick. A failed touchdown, loss of balance on the ground or leaving the authored surface can end a jump in `Fall`.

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

When a step reaches the lip, the simulation solves `remaining = (v + a × t) × t` for the time spent on the track. It records `lip_speed_kmh()` at the lip, carries the tangent velocity into the air and applies flight forces for the rest of the tick. The `Takeoff` event identifies the crossing tick. Its end-of-tick snapshot can already be past the lip. The speed reading stays available through landing and is empty before the crossing.

## Timing the takeoff (PHYS-03)

Start the desktop app with `--easy` or `--hard` to play. Press Space to leave the gate, release it and press it again to take off. C cycles the cameras. After `Finished` or `Fall`, a left/right click, Space or R creates a clean next attempt at the gate without leaking the confirming input into its start or takeoff. Easy mode shows an approach notice, a takeoff prompt in the title and green skis during the timing window. Hard mode uses the same athlete and equations and hides the timing cues. Running without arguments opens the hill viewer.

The first rising edge of `JumpInput::takeoff` during the inrun is recorded at the beginning of its fixed tick. Holding it through the start gives no impulse. The cue estimates the remaining time from track length and current speed. A press in the final estimated 240 ms prepares a table takeoff. At the lip, the solver uses the actual fractional crossing time to grade that press. Positive error means late. The ideal press leads the lip by 120 ms. Earlier presses launch directly from the inrun as described in PHYS-06.

```text
error   = press time − (lip time − 0.120 s)
quality = max(0, 1 − abs(error) / 0.120 s)
impulse = (180 + 1.1 × takeoffSkill) × quality  [N·s]
Δv      = table unit normal × impulse / massKg
```

The tunable skill rating ranges from 0 to 100 and defaults to 70. The impulse changes velocity at the lip and the existing integrator advances position through the rest of the tick. The recorded lip speed is measured immediately before the push. `takeoff_result()` exposes the signed timing error and impulse for the recorded attempt.

The render pose follows the simulated ski contact point. At each fixed tick it updates leg extension, ski pitch and the half-angle between each ski and the centreline. The renderer interpolates those values and builds a connected figure from a smooth, nondegenerate capsule mesh with fixed-length shins, thighs, arms, torso, boots, bindings, gloves, helmet, goggles and two 2.45 m skis. A press near the lip starts leg extension. The skis open into a V in flight and close after contact.

To reproduce the timing comparison on gate 14 in Zakopane, run the three commands at the same frame rate. The CLI samples the estimated time at each render frame to schedule its simulated button press. At 120 FPS it can issue one input per physics tick.

```powershell
foreach ($timing in 'coast','ideal','late') {
    .\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\zakopane.json 120 18 14 $timing | Select-Object -Last 1
}
```

| Input | Timing error | Impulse | Landing distance |
| --- | ---: | ---: | ---: |
| Coast | — | 0 N·s | 29.59 m |
| Ideal target | +6.18 ms | 243.76 N·s | 94.51 m |
| Late target | +97.85 ms | 47.44 N·s | 36.50 m |

All three runs reach the lip at 87.622 km/h. Distances use the neutral flight posture in still air.

## Aerodynamic flight (PHYS-04)

Each airborne step, including the fraction after leaving the table, evaluates `u = ground velocity − wind` in hill coordinates. Positive x points downhill, positive y up, and positive z across the hill. `JumpConfig::windMps` supplies a uniform wind vector and defaults to still air. The CLI accepts a positive headwind as a convenience and converts it to a negative x component. Wind acts on flight only in this revision.

The skier adjusts ski pitch toward the relative flight-path angle plus 0.28 radians of neutral incidence. W lowers the ski tips and S raises them in the side camera. A/D banks the skier, tilting the lift vector. Q narrows the skis and E opens them. Releasing the controls returns the skier toward the neutral V. The physics step and rendered pose share ski pitch, opening and bank.

`flight_loads` calculates the signed angle of attack from the flow projected onto the ski chord and banked normal. A piecewise-linear table gives lift and drag coefficients over the full angular range. Lift rises to a peak at 30° and falls toward broadside. A wider V increases both coefficients. The reference area is 0.65 m². These are provisional game coefficients for PHYS-07 calibration. Wind-tunnel research provides context for using posture-dependent aerodynamic forces. [Barnes, Tuplin and Walker, *Flight dynamics of ski jumping*](https://doi.org/10.1177/17543371221111625)

```text
q = 0.5 × air density × |u|²
drag = −unit(u) × q × area × CD
lift = unit(normal perpendicular to u) × q × area × CL
```

The 120 Hz semi-implicit step adds gravity and damps lateral velocity at 2.5/s. Bank approaches its target exponentially at 5/s and stays within ±0.30 radians. Direction normalization handles vanishing flow and degenerate lift directions. The solver limits relative airspeed and ground speed to 80 m/s and aerodynamic acceleration to 120 m/s². Those limits bound numerical extremes. Swept terrain contact still determines landing. Passing the end of the outrun or descending below the surface outside its width ends the jump as a fall.

To reproduce the wind comparison, run from the project root.

```powershell
foreach ($wind in -3,0,3) {
    .\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\zakopane.json 120 18 14 ideal $wind | Select-Object -Last 1
}
```

| Wind | Lip speed | Landing distance |
| --- | ---: | ---: |
| 3 m/s tailwind | 87.622 km/h | 79.69 m |
| Calm | 87.622 km/h | 94.51 m |
| 3 m/s headwind | 87.622 km/h | 117.42 m |

`last_flight_loads()` exposes the last airborne force evaluation in newtons, the capped airspeed in m/s, the angle of attack in radians and the coefficient pair. The regression suite checks force directions, speed-squared scaling, ski opening, stall, reversed and zero flow, bounded bank, and the same takeoff in opposing winds.

## Landing and outrun (PHYS-05)

Press **T** or the gamepad east button shortly before touchdown. The first airborne press starts a single attempt. The simulation compares the press time with the fractional time of first contact from the terrain sweep. At contact it interpolates velocity and ski attitude, measures inward speed along the surface normal and compares ski pitch with the local slope.

| Touchdown | Game thresholds |
| --- | --- |
| Fall | No landing preparation, preparation below 80 ms, normal speed above 8 m/s, absolute pitch error above 0.70 rad, or absolute bank above 0.28 rad |
| Telemark | Prepared at least 80 ms before contact, normal speed at most 6 m/s and absolute pitch error at most 0.40 rad |
| Parallel | Prepared at least 80 ms before contact with both landing buttons |

These are provisional gameplay parameters. A successful telemark staggers the boots by up to 0.30 m. Contact is evaluated at the front and rear of both skis, including pitch, V spread and foot stagger. The earliest swept tip contact determines the landing instant. `LandingResult::contactPosition` is the actual snow-contact point; `position` is the body reference used for calibrated distance. They need not coincide when one tip touches first. Normal speed and pitch error are measured from the contact normal and local slope rather than by freezing the skier at an arbitrary centre point. `landing_result()` retains the coordinates, time, style and impact measurements even after a later fall. With distance calibration it also stores raw metres and the awarded distance rounded down to the next half-metre, including exact half-metres unchanged. The optional `inMeasurementRange` flag compares the awarded distance with the published coverage when both are available. [FIS video distance measurement guidelines, §§1.2.2–1.2.3 and 1.3.1](https://assets.fis-ski.com/f/252177/753c59dd70/guidelines-vdm_eng_deu.pdf)

`impactCompression` absorbs the impact through knee and hip flexion. Its initial value is bounded by normal impact speed and releases smoothly during the landing. Ski pitch, spread, stagger and torso extension continue to follow the surface, so the pose no longer snaps from flight into a static landing crouch. This is a gameplay approximation of the force-absorption role described by landing biomechanics research, not a medical force model. [Ground Reaction Forces and Kinematics of Ski Jump Landing Using Wearable Sensors](https://pmc.ncbi.nlm.nih.gov/articles/PMC6539877/)

A fall retains tangential momentum instead of setting velocity to zero. The athlete slides along the authored surface with deceleration, while `fallProgress` blends the body into a side-lying pose and `fall_settled()` reports the eventual stop. The same path handles a hard landing, excessive pitch, loss of balance and an early return to the inrun. Position is clamped to the authored domain before normals are evaluated, including extreme wind. The application advances this sequence until both slide and pose have settled, so a fall is no longer a single frozen frame. Damped animation targets are interpolated rather than switching joint transforms discontinuously. [Spring-based Animation and Quaternions](https://toqoz.fyi/springs.html)

After touchdown the skier carries forward tangential speed, follows the hill surface and uses the remainder of the contact tick to glide. Braking on the outrun reduces horizontal speed to zero at the end of the course. Full lateral input (magnitude above 0.95) can cause a physical fall during the glide. For judging, combine the terminal state with `fall_line_status()`. A fall beyond the verified line remains judged; a fall before or exactly on it is outside the judged section. A missing line produces `Unverified`. Zakopane places this red line at U, the start of the outrun. [FIS ICR, §§417.4 and 431.2.3](https://assets.fis-ski.com/f/252177/x/c67426c343/icr-ski-jumping-2024_e_clean.pdf)

To reproduce a telemark on gate 14 in the v14 profile, press on tick 1019 at 120 FPS. Contact occurs at 8.688178 s with about 205 ms of lead. Raw distance is 85.134697 m and the awarded distance is 85.0 m.

```powershell
.\build\windows-release\tools\ski_jump_cli.exe .\data\hills\zakopane.json 120 18 14 ideal 0 1019 telemark
```

Final visual checks show a [safe landing](../graphics/landing-safe.jpg), [contact and initial absorption](../graphics/fall-contact.jpg), [the roll onto the side](../graphics/fall-roll.jpg) and the [settled fall](../graphics/fall-settled.jpg). The fall sequence was captured from the real Release application rather than assembled from physics-free poses.

## Jump controls, cameras and telemetry (PHYS-06)

Either mouse button or both together release the gate. Release the starting buttons before pushing off. On the inrun, pressing both produces a symmetric takeoff. Pressing left or right alone pushes from that ski with 70% of the two-ski impulse at the same timing. The push tilts 0.30 radians towards the loaded side and starts a bank that fades in flight. A short tap commits on release. A held press allows two physics ticks for the other button to join, shortened near the lip. Space selects a two-ski takeoff.

In flight, push the mouse away to lean down towards the skis or pull it towards you to straighten. The angle persists between movements. The legs pivot at the boots and hips, and the torso follows the lean. Left and right clicks select opposite leading feet for the telemark. A second button pressed within 50 ms while the first remains down selects parallel landing. Impact speed, attitude and landing preparation still determine whether the athlete stays upright.

A takeoff before the preparation window applies the athlete's impulse along the local inrun normal on that tick. Flight begins at the current position and the inrun sweep detects a return to the track. That fall has no landing distance. A skier who clears the lip continues in normal flight. The optional timing error applies only to table takeoffs. Use `ski_jump_cli data/hills/zakopane.json 120 18 14 early` to reproduce a jump in the first tick after release. In this example the athlete returns to the track at tick 103 and the CLI returns the fall status (exit code 1).

Keys 1–4 select the side, following, gate and TV views. The gate camera pans from the starting gate. TV uses fixed stations on the inrun, landing and outrun. Key 5 restores the free camera. F3 toggles the Dear ImGui telemetry window. The optional `--debug-graphs` argument opens it at launch. Five plots retain up to 24 seconds of fixed-step samples at 30 Hz, with speed in km/h, clearance in metres, angle of attack in degrees and lift and drag in newtons. R clears the history and starts a fresh attempt.

## Immutable snapshots and interpolation

Each active tick publishes a new `JumpSnapshot` with tick, simulation time, state, position, velocity, pitch and balance. All fields are `const`; tests enforce this at compile time. The simulation retains only the two newest snapshots.

`interpolated(alpha)` clamps alpha to 0–1 and returns a new immutable value between those states. It never changes the authoritative current tick. Position, velocity, time, pitch and balance are interpolated; the state and tick identify the newest fixed state.

## Input recording

Every active fixed tick appends `TickInput` with its tick number, state at the beginning of the tick and complete `JumpInput` value. This includes start, takeoff, telemark, leading foot, parallel landing, cancel, pitch, lateral balance and ski spread. A render frame that produces several physics ticks records each tick separately, so replay code does not have to reconstruct input from frame rates.

`input_log()` and `events()` return const views owned by the simulation. `profile()` exposes the same hill profile used for takeoff geometry, swept landing contact and calibrated distance reporting.

## Command-line verification

The `tools` directory is built in both full and headless configurations. Run from the repository root:

```powershell
.\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\test_hill.json 30 18
.\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\test_hill.json 60 18
.\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\test_hill.json 144 18
```

Arguments are hill path, render-frame rate, duration in seconds (default 18), gate number (default 1), takeoff input (`coast`, `early`, `ideal` or `late`), headwind in m/s and an optional telemark press tick. Inputs are sampled at render frames. Use 120 FPS for tick-exact presses. The CLI reports the stored touchdown distance and the current position. A finished run returns exit code zero. The three K60 runs above finish at tick 1359 with a lip speed of 58.865517 km/h.

To compare adjacent gates on the Zakopane winter profile, run from the repository root.

```powershell
foreach ($gate in 13,14,15) {
    .\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\zakopane.json 60 24 $gate | Select-Object -Last 1
}
```

With the default coefficients, the three runs produce 87.291486, 87.622090 and 87.950818 km/h respectively. These are simulation results.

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

PHYS-03 tests verify early, late, ideal, held and repeated takeoff inputs, the signed timing error, the impulse derived from it, launch velocity changes and the resulting different landing trajectories. The articulated pose is interpolated from the same fixed states used by the physics.

PHYS-04 tests evaluate the polar at 3° increments from −180° to 180°. They cover zero and reversed flow, lift perpendicular to the wind, drag opposing it, dynamic-pressure scaling, ski-opening coefficients, stall, bounded bank, lateral damping, extreme finite wind and saturated controls. Integration runs on Zakopane confirm the same lip speed in calm and opposing winds and ordering of headwind, calm and tailwind landing distances. A 1600-frame desktop run with synchronization validation also completed with zero validation errors and zero live VMA allocations.
