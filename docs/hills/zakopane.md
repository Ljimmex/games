# Wielka Krokiew winter reference profile

The scene follows the supplied DSJ4 hill description `Zakopane-HS140-POL-3666-v14.xml` by Patryk Szajer, with the judge tower and stands by Marcin Przybyła. `tools/import_zakopane_v14.py` regenerates the playable profile and the static winter venue from that XML. FIS winter certificate 105/POL, issued on 9 December 2022 and valid through 30 April 2028, remains the source for the official K125/HS140 identity and competition factors. The window deliberately labels the reconstructed geometry as approximate.

## Visual layout

The playable start and visible beam use gate 12, as specified by the XML. The imported `zakopane-v14.glb` contains the authored structural beams, pillars, railings, gate-number meshes, judge figures, winter distance plates, banners, twigs and side fences. The engine still generates the collision surface, terrain and trees; tree placement uses the environment seed, so repeated captures are reproducible.

The older [gate terrace](../graphics/dsj4-final-gate.jpg) and [stadium](../graphics/dsj4-final-venue.jpg) captures show the previous v4 reconstruction, not the current v14 venue.

## DSJ4 inrun

The takeoff lip is the origin. Horizontal x increases downhill, y increases upward and each slope is dy/dx. The DSJ4 parameters are total inrun length e = 92.42 m, upper angle 35°, takeoff-table angle 11.5°, transition radius 93 m, table length 6.75 m and gate spacing 0.54 m.

The circular transition turns through 35° − 11.5° = 23.5°, so its arc length is 38.144171 m. The upper straight therefore occupies 47.525829 m before the arc and the 6.75 m straight table complete the 92.42 m total. The resulting stations are:

| Station | Model x, y (m) | Downhill angle |
| --- | --- | --- |
| Top of the inrun | −80.346763, 43.557287 | 35.0° |
| Start of the R93 arc | −41.415882, 16.297591 | 35.0° |
| Start of the straight table | −6.614492, 1.345734 | 11.5° |
| Takeoff lip | 0.000000, 0.000000 | 11.5° |

DSJ4 measures the 0.54 m gate spacing horizontally. All gates lie on the 35° upper straight, so the simulation stores `sInrunMeters = (34 − gate number) × 0.54 / cos(35°)`. The playable default is gate 12. Gate 34 is at the top of the inrun. The inrun is 2.60 m wide.

## DSJ4 landing and outrun

The landing profile uses the v14 angular constraints and arc lengths. The P–K radius is `19.23 / (37.2° − 34.2°)` ≈ 367.265947 m and the K–L radius is `15.77 / (34.2° − 32.0°)` ≈ 410.706565 m. Each arc is sampled into Hermite knots for the engine. The XML's `rl="390"` is not used by the DSJ4 landing-profile generator. This is a reconstruction of the supplied profile, not a new homologation measurement.

| Station | Sport distance | Model x, y (m) | Downhill angle | Width (m) |
| --- | ---: | --- | ---: | ---: |
| F, below the lip | — | 0.000000, −3.130000 | 6.2° | 12.0 |
| P, start of landing area | 105 m | 92.025418, −51.099784 | 37.2° | 23.114181 |
| K, construction point | 125 m | 107.640000, −62.320000 | 34.2° | 25.0 |
| L, hill size | 140 m | 120.850013, −70.931499 | 32.0° | 25.544892 |
| U, lowest point | — | 180.370013, −89.681499 | 0° | 28.0 |
| End of the outrun | — | 283.370013, −82.681499 | 4.405° | 28.0 |

The L–U transition uses the XML offsets `r2x=59.52` and `r2y=18.75`. After U, the outrun remains flat for `ar=8` m, enters a 103 m radius rise and ends 103 m farther along x and 7 m higher, using `a=103`, `nr=103` and `hr=7`. Intermediate widths are linearly interpolated between the DSJ4 endpoint values. Distance plates appear every 5 m on both sides. `measuredMarkers` anchors P105, K125 and HS140 to the exact coordinates in this table, so `distance_at_contact` and the inverse line mapping use the same profile as collision detection and rendered markings.

## Differences from the FIS-based reconstruction

| Quantity | Current DSJ4 profile | Earlier FIS-based model |
| --- | ---: | ---: |
| Total inrun length | 92.42 m | 97.80 m |
| Gate spacing | 0.54 m | 0.6303 m |
| Takeoff-table length and angle | 6.75 m, 11.5° | 6.50 m, 11.0° |
| P sport distance | 105 m | 109 m |
| K position | 107.64, −62.32 m | 107.76, −62.37 m |
| L position | 120.850013, −70.931499 m | 120.367059, −70.494695 m |
| Outrun after U | 8 m flat, then the authored 7 m rise | Assumed 17° uphill transition |

The certificate's individual K dimensions give h/n ≈ 0.579, close to its printed h/n = 0.575. DSJ4 and FIS share K125 and HS140 but do not share every coordinate or the P calibration anchor. These differences are intentional and documented rather than hidden by forcing the profiles to agree. [FIS winter certificate](https://www.fis-ski.com/DB/v2/download/homologation/34895/certificate) · [PZN archive drawing](https://www.pzn.pl/uploaded_images/1626898778_1626861688pzn-zakopane-1-125-sn-2018-hs-140.pdf)

## Competition data and record limitations

The January 2026 World Cup used 1.8 points per metre, a gate factor of 7.56 points per metre and headwind/tailwind factors of 10.80 and 16.20 points per m/s. For example, a 138.0 m jump earned 83.4 distance points, matching 60 + (138 − 125) × 1.8. [FIS individual result](https://medias3.fis-ski.com/pdf/2026/JP/3114/2026JP3114RL.pdf) · [Event archive](https://www.fis-ski.com/DB/general/event-details.html?eventid=58104&seasoncode=2026&sectorcode=JP)

| Evidence | Meaning in this profile |
| --- | --- |
| DSJ4 P/K/L stations | Calibrated visual and collision anchors at 105, 125 and 140 m |
| FIS certificate | Official K/HS identity, inrun/landing comparison and competition factors |
| Official measurement range | Unverified; `reference.measurementRangeMeters` remains `null` |
| Competition fall line | Set to U at the start of the outrun; the red stripe is rendered and a later fall remains judged |

FIS assigns fall-line placement to the jury. This reconstruction uses U as its local gameplay fall line, so a fall beyond the red stripe remains judged. The organiser's measurement plan or camera calibration would still be needed to establish official distance-measurement coverage. [FIS Ski Jumping ICR](https://assets.fis-ski.com/f/252177/x/c67426c343/icr-ski-jumping-2024_e_clean.pdf) · [FIS video distance measurement guidelines](https://assets.fis-ski.com/f/252177/753c59dd70/guidelines-vdm_eng_deu.pdf)
