# Environment profiles and prefab registry (HILL-09)

HILL-09 separates a hill's visual scenery from its competitive definition. A hill JSON can reference an external `EnvironmentProfile` without changing the inrun, landing, outrun, gates, wind zones, distance calibration, homologation identity or record eligibility metadata.

Old hill files remain valid. The fictional K30 definition intentionally has no environment field and uses the built-in scenery. The fictional K60 references `test-winter.json`, which selects the procedural Zakopane-style terrace and stadium without importing incompatible v14 geometry.

## Hill reference

Add an optional relative path to the hill JSON:

```json
{
  "id": "zakopane-wielka-krokiew",
  "environmentProfile": "environments/zakopane-winter.json"
}
```

The path is resolved relative to the hill JSON, not the process working directory. Absolute paths, rooted paths and paths containing a `..` component are rejected. This keeps a hill and its visual dependencies inside one portable package.

The application copies referenced profiles beside the hill files under `app/hills/`. The existing Zakopane launch command therefore remains unchanged:

```powershell
.\build\windows-debug\app\skoki_app.exe .\build\windows-debug\app\hills\zakopane.json
```

## EnvironmentProfile version 1

```json
{
  "hillId": "zakopane-wielka-krokiew",
  "version": 1,
  "revision": "winter-default.1",
  "units": "m",
  "seed": 2027,
  "prefabs": {
    "tree": "tree.pine.snow.v1",
    "tower": "tower.judge.wood.v1",
    "stand": "stand.wood.six-row.v1"
  }
}
```

The schemas are `data/hills/hill.schema.json` and `data/hills/environment.schema.json`. `ski_sim` performs the cross-file and registry checks that JSON Schema cannot express on its own:

| Field | Runtime contract |
| --- | --- |
| `hillId` | Must exactly match the owning hill's `id`. |
| `version` | Only integer schema version `1` is accepted. |
| `revision` | Nonblank visual revision, independent of the sport geometry revision. |
| `units` | Must be `m`; feet and other unit systems are rejected rather than silently converted. |
| `seed` | Integer from 0 through 4294967295. |
| `prefabs` | Must name registered tree, tower and stand prefabs. |

Version 1 built-in registry:

| Prefab ID | Scene role |
| --- | --- |
| `tree.pine.snow.v1` | Shared low-poly snow-covered pine mesh used by instancing. |
| `tower.judge.wood.v1` | Judge tower generated with the hill scenery. |
| `stand.wood.six-row.v1` | Six-row wooden outrun stand. |

An unknown ID fails during `load_hill`, including in headless tools. The renderer never silently substitutes a missing prefab.

## Scenery selection and overrides

`hill_scene_seed(definition, fallback)` selects the environment seed when a profile exists and otherwise returns the legacy fallback. The desktop app uses 2027 as that fallback. An explicit `SKI_SCENE_SEED` environment variable still overrides both sources for reproducible visual testing.

The profile's seed changes procedural tree placement and height only. Terrain, K/HS lines, collision queries and calibrated distances are generated from the same sport data as before. Prefab IDs describe visual content and are not part of the hill's competitive identity.

## Measurement and record invariant

`EnvironmentProfile` has no fields for sport geometry, scoring, calibration or homologation. Changing its seed, revision or registered prefab selection cannot alter:

- `HillProfile::sample_height`, `sample_normal` or `sweep_contact`;
- `distance_at_contact` and `cross_section_at_distance`;
- K, HS or measured marker coordinates;
- `homologationId`, sport `revision` or `HillReference` record metadata.

The HILL-09 scene test builds the same hill with seeds 2027 and 17. It requires identical terrain and line meshes, identical measurement results and different tree instance transforms. This is the migration guard for future visual-only edits.

## Verification coverage

Catch2 tests cover:

- the legacy K30 file without an environment reference and the styled K60 profile;
- loading Zakopane's external profile;
- mismatched `hillId`, unsupported versions and units, blank revisions;
- missing files and parent-directory references;
- negative/overflowing seeds through the JSON loader contract;
- unknown tree, tower and stand registry IDs;
- unchanged sport identity, geometry, calibration and collision-related queries after a visual-only change.

Run the normal verification:

```powershell
cmake --build --preset headless-debug
ctest --preset headless-debug --output-on-failure
cmake --build --preset windows-debug
ctest --preset windows-debug --output-on-failure
```
