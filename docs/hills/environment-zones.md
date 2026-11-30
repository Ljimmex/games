# Procedural environment zones and exclusions (HILL-10)

HILL-10 replaces the single global tree random stream with deterministic environment zones. Vegetation is placed outside the competitive corridor, inrun structure, camera clearance strip and existing infrastructure. The system consumes the HILL-09 environment seed but does not modify the authored hill surface, collision geometry or distance calibration.

The public API is in `engine/scene/include/ski_scene/hill_environment.hpp`; the Vulkan renderer still receives one shared tree mesh and ordinary VK-07 instance transforms.

## Default layout

`make_environment_layout(profile)` creates four allowed polygons in the world x/z plane:

| Stable zone ID | Region | Trees | Offset from authored course edge |
| --- | --- | ---: | ---: |
| `landing-far` | Negative-z side of the landing | 14 | 12–18 m |
| `outrun-far` | Negative-z side of the outrun | 8 | 12–18 m |
| `landing-near` | Positive-z side of the landing | 10 | 9–14 m |
| `outrun-near` | Positive-z side of the outrun | 6 | 9–14 m |

The polygons follow the authored width at their endpoints, so they remain valid for K60, K30 and the much longer Zakopane profile. Each zone has a target tree count and a height range of 3.8–8.6 m. A zone that cannot place its complete population after a bounded number of attempts reports an error instead of silently returning a partial result.

## Masks and full prefab outlines

`evaluate_environment_candidate()` checks candidates in this order:

1. The complete footprint must fit inside the allowed zone polygon.
2. `Course`: a polygon following the landing/outrun edges with a 2 m safety margin.
3. `Track`: the inrun and support corridor, including its transverse footprint.
4. `Camera`: an 8 m positive-z strip outside the course, preserving the side-camera sightline.
5. `Infrastructure`: footprints of the judge tower and six-row stand.
6. `GroundSlope`: the generated height field must have a local gradient no greater than 0.55.

A tree uses a circular footprint with radius `0.30 × height`, which encloses the low-poly crown. Polygon tests combine point containment with point-to-edge distances. A candidate whose origin is valid but whose crown crosses a boundary is rejected. This behaviour is tested at both zone and exclusion edges.

## Placement height field

`environment_height(profile, x, z)` is a visual-only height function. It starts at the authored surface height, applies the existing 0.30 m surface offset, rises by 0.025 m per metre outside the course and adds a small smooth sinusoidal variation. Finite differences of the same function drive the slope mask.

The height field determines object bases only. It does not replace `HillProfile::sample_height`, create a collision surface or move any terrain vertex. Consequently tree placement cannot change jump measurement or contact results.

## Stable zone random streams

The implementation never uses `std::hash`, whose result is not a portable persistence contract. A stable FNV-1a hash of the zone ID is mixed with the profile seed and passed through a fixed integer mixer before constructing that zone's `std::mt19937` stream.

Every accepted tree stores its zone ID and zone-local index. Material selection also derives from those stable identifiers. As a result:

- the same profile and seed reproduce the same placements and `environment_tree_hash`;
- changing the profile seed changes the layout;
- adding, removing or reordering another zone does not consume random numbers from existing zones;
- duplicate zone IDs are rejected explicitly.

The hash covers zone ID, local index, position, height and material, with floating-point values quantized to one micrometre before hashing.

## Visual verification

Side camera:

![Environment zones from the side camera](../images/hill-10-side.png)

Free camera:

![Environment zones from the free camera](../images/hill-10-free.png)

Both views show an unobstructed course, inrun, camera strip, judge tower and stand. K60, K30 and Zakopane each produce the full 38-tree population while retaining the existing batched rendering path.

## Automated coverage

`tests/test_hill_environment.cpp` verifies:

- deterministic layout hashes and exact repeated placements;
- a different hash for a different seed;
- all 38 final candidates passing their zone and exclusion checks;
- inserting a new zone at the beginning without changing any original tree;
- course, inrun, camera and infrastructure rejection reasons;
- complete prefab outlines at allowed-zone and exclusion boundaries.

Existing HILL-09 tests continue to require identical terrain and sport measurement across visual-only changes. The unchanged `ski_sim` contact suite provides an additional collision regression check.
