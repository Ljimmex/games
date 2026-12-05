# Wielka Krokiew winter reference profile

The scene follows the supplied gate photograph and the DSJ4 hill description `Zakopane-HS140-POL-106-v4.xml` by Jussi Koskela and Maciej Sylwestrzuk. The engine builds its own geometry and materials rather than importing the DSJ4 mesh. FIS winter certificate 105/POL, issued on 9 December 2022 and valid through 30 April 2028, remains the source for the official K125/HS140 identity and competition factors. The window deliberately labels the reconstructed geometry as approximate.

## Visual layout

The terraced start uses black-on-white gate numbers, ceramic grooves, green wind panels and an open wire fence. The playable start and visible beam use gate 13. Beyond the start, the scene contains a green plastic mat over the landing and outrun, a wooden judge tower near K, a covered grandstand with a seated crowd on the flat start of the outrun, five floodlight masts, four wind flags, a back fence and the `ZAKOPANE` name painted on the slope. Crowd and tree placement use the environment seed, so repeated captures are reproducible.

The latest comparison captures are [the gate terrace](../graphics/dsj4-final-gate.jpg) and [the stadium](../graphics/dsj4-final-venue.jpg).

## DSJ4 inrun

The takeoff lip is the origin. Horizontal x increases downhill, y increases upward and each slope is dy/dx. The DSJ4 parameters are total inrun length e = 92.42 m, upper angle 35°, takeoff-table angle 11.5°, transition radius 93 m, table length 6.75 m and gate spacing 0.54 m.

The circular transition turns through 35° − 11.5° = 23.5°, so its arc length is 38.144171 m. The upper straight therefore occupies 47.525829 m before the arc and the 6.75 m straight table complete the 92.42 m total. The resulting stations are:

| Station | Model x, y (m) | Downhill angle |
| --- | --- | --- |
| Top of the inrun | −80.346763, 43.557287 | 35.0° |
| Start of the R93 arc | −41.415882, 16.297591 | 35.0° |
| Start of the straight table | −6.614492, 1.345734 | 11.5° |
| Takeoff lip | 0.000000, 0.000000 | 11.5° |

All 34 gates use `sInrunMeters = (34 − gate number) × 0.54`. The engine's playable default remains gate 13 for continuity with the existing capture and input workflow. Gate 34 is at the top of the inrun. The inrun is 2.60 m wide.

## DSJ4 landing and outrun

The landing profile uses the DSJ4 angular constraints and effective circular fits. The raw P–K and K–L radii are approximately 367.27 m and 410.71 m. The P–K fit uses their average, approximately 388.99 m; K–L retains 410.71 m. This is a reconstruction of the supplied profile, not a new homologation measurement.

| Station | Sport distance | Model x, y (m) | Downhill angle | Width (m) |
| --- | ---: | --- | ---: | ---: |
| F, below the lip | — | 0.000000, −3.130000 | 6.2° | 12.0 |
| P, start of landing area | 105 m | 91.101963, −50.436215 | 37.2° | 23.0 |
| K, construction point | 125 m | 107.640000, −62.320000 | 34.2° | 25.0 |
| L, hill size | 140 m | 120.850013, −70.931499 | 32.0° | 26.5 |
| U, lowest point | — | 180.370013, −89.681499 | 0° | 28.0 |
| End of the outrun | — | 283.370013, −89.681499 | 0° | 28.0 |

The outrun is flat for 103 m after U. Intermediate widths are visual reconstructions between the DSJ4 endpoint values. `measuredMarkers` anchors P105, K125 and HS140 to the exact coordinates in this table, so `distance_at_contact` and the inverse line mapping use the same profile as collision detection and rendered markings.

## Differences from the FIS-based reconstruction

| Quantity | Current DSJ4 profile | Earlier FIS-based model |
| --- | ---: | ---: |
| Total inrun length | 92.42 m | 97.80 m |
| Gate spacing | 0.54 m | 0.6303 m |
| Takeoff-table length and angle | 6.75 m, 11.5° | 6.50 m, 11.0° |
| P sport distance | 105 m | 109 m |
| K position | 107.64, −62.32 m | 107.76, −62.37 m |
| L position | 120.850013, −70.931499 m | 120.367059, −70.494695 m |
| Outrun after U | Flat for 103 m | Assumed 17° uphill transition |

The certificate's individual K dimensions give h/n ≈ 0.579, close to its printed h/n = 0.575. DSJ4 and FIS share K125 and HS140 but do not share every coordinate or the P calibration anchor. These differences are intentional and documented rather than hidden by forcing the profiles to agree. [FIS winter certificate](https://www.fis-ski.com/DB/v2/download/homologation/34895/certificate) · [PZN archive drawing](https://www.pzn.pl/uploaded_images/1626898778_1626861688pzn-zakopane-1-125-sn-2018-hs-140.pdf)

## Competition data and record limitations

The January 2026 World Cup used 1.8 points per metre, a gate factor of 7.56 points per metre and headwind/tailwind factors of 10.80 and 16.20 points per m/s. For example, a 138.0 m jump earned 83.4 distance points, matching 60 + (138 − 125) × 1.8. [FIS individual result](https://medias3.fis-ski.com/pdf/2026/JP/3114/2026JP3114RL.pdf) · [Event archive](https://www.fis-ski.com/DB/general/event-details.html?eventid=58104&seasoncode=2026&sectorcode=JP)

| Evidence | Meaning in this profile |
| --- | --- |
| DSJ4 P/K/L stations | Calibrated visual and collision anchors at 105, 125 and 140 m |
| FIS certificate | Official K/HS identity, inrun/landing comparison and competition factors |
| Official measurement range | Unverified; `reference.measurementRangeMeters` remains `null` |
| Competition fall line | Unverified; `reference.fallLineX` remains `null` and the stripe is omitted |

FIS assigns fall-line placement to the jury. The organiser's measurement plan or camera calibration would be needed to establish official coverage and fall-line eligibility for records. The DSJ4 visual profile does not supply that missing evidence. [FIS Ski Jumping ICR](https://assets.fis-ski.com/f/252177/x/c67426c343/icr-ski-jumping-2024_e_clean.pdf) · [FIS video distance measurement guidelines](https://assets.fis-ski.com/f/252177/753c59dd70/guidelines-vdm_eng_deu.pdf)
