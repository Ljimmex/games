# Inverse hill-distance mapping (HILL-07)

HILL-07 provides one headless API for converting a sport distance in metres into a cross-section of the landing hill or outrun. Scoring, contact queries, distance stripes and future line-to-beat rendering now share the same calibration instead of maintaining separate approximations.

## Public API

The API is declared in `sim/hill/include/ski_sim/hill/hill_profile.hpp` and is available through `ski::sim` without Vulkan, SDL or a GPU:

```cpp
const ski::sim::hill::HillProfile profile(definition);
const auto target = profile.cross_section_at_distance(60.0);

if (target.status == ski::sim::hill::DistanceQueryStatus::Ok) {
    // target.x, target.y: surface position in metres
    // target.normal: unit surface normal in the vertical x/y plane
    // target.width: full authored width at this station, in metres
}
```

`has_distance_calibration()` reports whether the profile can invert distances. A valid calibration needs two stations. A single authored marker at positive x with a positive distance receives the same implicit `(x=0, distance=0)` anchor used by forward distance queries, so that combination is also sufficient.

## Mapping and boundary contract

`distance_at_contact(x)` maps a surface coordinate to sport distance. It interpolates linearly between adjacent calibration markers and extends the nearest calibrated slope before the first marker and after the last one. `cross_section_at_distance(distance)` analytically inverts those same linear spans. It does not perform an independent geometric approximation or iterative search.

Exact marker distances return their authored x coordinates directly. This includes K60 and HS65 on the fictional K60 hill, K30 and HS34 on the training hill, and P109, K125 and HS140 on the Zakopane reference profile. Intermediate distances round-trip through `distance_at_contact` within floating-point tolerance.

The inverse mapping accepts targets over the closed physical range from `landing().min_x()` through `outrun().max_x()`. Calibration extrapolation is still used inside that range. Finite targets outside it return an explicit status rather than being clamped or throwing:

| Status | Meaning |
| --- | --- |
| `Ok` | The target is on the authored landing/outrun and all cross-section fields are populated. |
| `Uncalibrated` | Fewer than two effective calibration stations exist; no position is returned. |
| `BeforeLanding` | The finite target is below the distance mapped to the first landing cross-section. |
| `AfterOutrun` | The finite target is beyond the distance mapped to the final outrun cross-section. |

NaN and infinite targets are programming errors and throw `std::invalid_argument`. Existing out-of-range behaviour of `distance_at_contact(x)` is unchanged.

## Scene integration

`engine/scene/src/hill_scene.cpp` no longer contains a 50-step binary search or its own calibration checks. K, HS and five-metre stripes call `cross_section_at_distance`, skip targets whose status is not `Ok`, and use the returned x coordinate for both stripe geometry and signs. This keeps rendered K/HS positions aligned with jump scoring and collision contacts.

The change does not alter the hill definition JSON, collision detection, calibration data, terrain tessellation or Vulkan resource ownership.

## Verification

The HILL-07 Catch2 cases in `tests/test_hill_contact.cpp` cover:

- exact authored markers on K60, K30 and Zakopane;
- interpolation between every adjacent pair of markers;
- x/y, unit normal and full-width results;
- forward/inverse round trips;
- both physical endpoints and explicit outside-range statuses;
- a target located entirely on the outrun;
- empty, single-marker and implicitly anchored calibration;
- NaN and infinite targets.

Run the standard verification from the repository root:

```powershell
cmake --build --preset headless-debug
ctest --preset headless-debug --output-on-failure
cmake --build --preset windows-debug
ctest --preset windows-debug --output-on-failure
```

The renderer can additionally be exercised with `SKI_VK03_FRAMES=120` for the default K60, `training_hill.json` and `zakopane.json` scenes.
