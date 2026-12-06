# Shared hill-line layer (HILL-08)

HILL-08 introduces one metric description and one geometry path for fixed and moving hill lines. Measured markers, five-metre ticks, K, HS, the outrun fall line and a dynamic target now use the same owner/style/label/visibility descriptors. The implementation is in `engine/scene/` and remains independent of Vulkan, SDL and window input.

## Architecture

`HillLineManager` creates and owns the standard descriptor list for a `HillDefinition`. `HillLineRenderer` resolves those descriptors against a `HillProfile` and returns `HillLineRenderItem` values containing geometry and placement metadata.

Each descriptor contains:

- an owner: measurement, distance, construction point, hill size, fall line or target;
- a style corresponding to that role;
- a stable label such as `K`, `HS`, `Fall line` or `Target`;
- exactly one metric coordinate: sport distance in metres or a direct hill x coordinate;
- thickness, RGB colour, full-width/edge-only presentation and visibility;
- an optional out-of-range warning marker, enabled for the dynamic target.

Distance-based lines use `HillProfile::cross_section_at_distance()` from HILL-07. They therefore share the calibration used by collision scoring and preserve exact K/HS marker positions. Direct-x lines are used for measured stations and the authored fall line. The fall line is rendered as a dashed row of dark-green twigs rather than a solid red stripe.

The manager exposes a stable target slot. `set_target_distance()`, `set_target_visible()` and `clear_target()` modify only that descriptor. `render_line(target_index)` resolves other descriptors only to detect overlap and generates geometry only for the requested target. `build_hill_scene()` copies the resulting meshes into the existing VK-06 marking slots, so terrain meshes and terrain upload counts are untouched.

## Placement and overlap

`HillLinePlacement` distinguishes `Ok`, `Hidden`, `Uncalibrated`, `BeforeLanding` and `AfterOutrun`. A hidden or uncalibrated line has no geometry. These states are data, not implicit missing meshes, which allows a future HUD to explain why a line is unavailable.

When several visible lines resolve to the same x coordinate, the renderer reports `overlap_count` and a deterministic `overlap_index`. Their geometry is separated by 18 millimetres per overlap level. This prevents z-fighting without disabling depth testing or drawing through scenery. The target is generated last and uses a narrower yellow stripe, so a target coincident with K remains yellow while the wider red K border stays visible. Both descriptors and labels remain available.

A target outside the authored landing/outrun does not produce a misleading stripe at the requested distance or clamp itself to the boundary. It keeps an explicit placement status and displays a small yellow warning sign beside the corresponding physical endpoint. The sign uses the same depth-tested marking pipeline as the stripes and can be occluded by scene geometry.

## Application controls

From the repository root, show a target at 60 m:

```powershell
$env:SKI_HILL08_TARGET = '60'
.\build\windows-debug\app\skoki_app.exe
Remove-Item Env:SKI_HILL08_TARGET
```

Select the initial camera with `SKI_HILL08_CAMERA=side` or `free`. The **C** key still switches cameras interactively.

Run the two-frame-in-flight stress scenario:

```powershell
$env:SKI_VK03_FRAMES = '120'
$env:SKI_HILL08_STRESS = '1'
.\build\windows-debug\app\skoki_app.exe
Remove-Item Env:SKI_HILL08_STRESS, Env:SKI_VK03_FRAMES
```

Each state lasts four frames: target at K, target at HS, before landing, after outrun and hidden. The harness checks draw counts, instance counts, single-strip uploads in stable states and a constant terrain upload count. A target mesh size change can require repacking the shared VK-06 marking buffer; this updates buffer offsets but does not rebuild any other line descriptor or terrain geometry.

To load Zakopane instead of the fictional K60 hill:

```powershell
.\build\windows-debug\app\skoki_app.exe .\build\windows-debug\app\hills\zakopane.json
```

## Visual verification

Target coincident with K, side and free cameras:

![Yellow target overlapping red K from the side camera](../images/hill-08-side-overlap.png)

![Yellow target overlapping red K from the free camera](../images/hill-08-free-overlap.png)

Target after the outrun, side and free cameras:

![Out-of-range warning sign from the side camera](../images/hill-08-side-outside.png)

![Out-of-range warning sign from the free camera](../images/hill-08-free-outside.png)

The screenshots include the authored tower, stands, nets and trees as depth obstacles. Catch2 coverage additionally checks exact metric positions, labels and owners, stable non-target meshes, overlap metadata, warning geometry, hidden and uncalibrated states, and identical collision results before and after target changes.
