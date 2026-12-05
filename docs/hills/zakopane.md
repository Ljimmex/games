# Wielka Krokiew winter reference profile

The winter scene uses a terraced start, black-on-white gate numbers, ceramic grooves, green wind panels and an open wire fence. The source of the visual layout was the supplied gate photograph and the DSJ4 hill description `Zakopane-HS140-POL-106-v4.xml` by Jussi Koskela and Maciej Sylwestrzuk. The engine builds its own geometry and materials. The playable start and the visible beam use gate 13. The 34 reconstructed gate positions and K125/HS140 profile remain the source for the simulation.

The Zakopane K125 / HS140 profile uses FIS winter certificate 105/POL, issued on 9 December 2022 and valid through 30 April 2028. Pass `hills/zakopane.json` to the app to load it. The window labels the geometry as approximate because the certificate supplies dimensions and angles, while the engine needs a continuous surface. [FIS winter certificate](https://www.fis-ski.com/DB/v2/download/homologation/34895/certificate)

## Geometry

The takeoff lip is the origin. Horizontal x increases downhill, y increases upward, and each slope is the tangent of the signed surface angle. Sport distances use the P/K/L calibration.

| Station | Sport distance | Model x, y (m) | Downhill angle | Basis |
| --- | ---: | --- | ---: | --- |
| Takeoff | — | 0.00, 0.00 | 11.0° | Origin and table angle |
| P, start of landing area | 109 m | 94.76, −53.05 | 37.0° | Published distance and angle, derived coordinates |
| K, construction point | 125 m | 107.76, −62.37 | 34.3° | Published dimensions n and h |
| L, hill size | 140 m | 120.37, −70.49 | 31.3° | Published distance and angle, derived coordinates |
| U, lowest point | — | 179.94, −89.11 | 0° | Published vertical drop, derived x |

- **Inrun.** A 35° straight feeds a 90 m radius transition and a 6.50 m straight takeoff table. The upper straight fills the remaining length to 97.80 m. The inrun is 2.65 m wide and the lip sits 3.13 m above the landing surface.
- **Gates.** The certificate gives 34 gates and inrun lengths of 97.80 m and 77.00 m at the two ends. Gate 34 starts at the top. Gate 1 starts 20.80 m farther down. Intermediate stations use equal arc-length increments of 20.80 / 33 = 0.6303 m. The certificate also carries a 68 cm annotation. The January 2026 event lists gates 14 and 13 at −0.63 m and −1.26 m relative to gate 15, supporting the spacing derived from the endpoints. Individual positions remain approximate. [FIS results, statistics on page 3](https://medias3.fis-ski.com/pdf/2026/JP/3114/2026JP3114RL.pdf)
- **Landing.** From K, integrate a tangent rotating at constant rate over 16 m back to P and 15 m forward to L. This preserves the three published angles and both intervals. Fitting those constraints gives effective radii of about 340 m and 286 m around K, compared with the certificate's nominal 310 m. From L to U, tangent arcs of radii 168 m and 99.30 m meet at the angle that gives the specified vertical drop at U. The engine interpolates between the resulting knots with cubic Hermite curves.
- **Widths and outrun.** The landing starts at an assumed 6° with an 8 m width drawn from the archived PZN plan. Width varies linearly to 25 m at K and 27.50 m at U. The model uses the published 103 m outrun as horizontal extent. An assumed 30 m transition raises its grade from level to the specified 17° uphill angle. The transition length, widths between stations and surrounding scenery are approximate. Sensor positions are unknown, so the profile supplies no wind zones. [FIS dimensions](https://www.fis-ski.com/DB/v2/download/homologation/34895/certificate) · [PZN drawing](https://www.pzn.pl/uploaded_images/1626898778_1626861688pzn-zakopane-1-125-sn-2018-hs-140.pdf)

## Competition data and gaps

The January 2026 World Cup used 1.8 points per metre, a gate factor of 7.56 points per metre and headwind/tailwind factors of 10.80 and 16.20 points per m/s. For example, a 138.0 m jump earned 83.4 distance points, matching 60 + (138 − 125) × 1.8. The simulation uses the same distance mapping for contacts and K/HS stripes, with a nominal origin before P and extrapolation beyond L. [FIS individual result](https://medias3.fis-ski.com/pdf/2026/JP/3114/2026JP3114RL.pdf) · [Event archive](https://www.fis-ski.com/DB/general/event-details.html?eventid=58104&seasoncode=2026&sectorcode=JP)

| Evidence | Coverage or location | Meaning in this profile |
| --- | --- | --- |
| Certificate landing stations | P109 through L140 | Three anchors for model calibration |
| January 2026 event | Results include 105.0 m and 144.5 m | Confirms measured jumps at those distances |
| Official measurement range | Venue-specific endpoints unavailable in cited sources | `reference.measurementRangeMeters` is `null` |
| Competition fall line | Jury position unverified | `reference.fallLineX` is `null` and the scene omits the stripe |

FIS assigns fall-line placement to the jury. Verification requires the jury's position or a dated venue marking plan. The organiser's camera calibration or measurement plan would establish the official coverage endpoints. This revision cannot establish eligibility for records that require those checks. [FIS Ski Jumping ICR](https://assets.fis-ski.com/f/252177/x/c67426c343/icr-ski-jumping-2024_e_clean.pdf) · [FIS video distance measurement guidelines](https://assets.fis-ski.com/f/252177/753c59dd70/guidelines-vdm_eng_deu.pdf)

## Differences between sources

| Quantity | Archived PZN winter drawing, 2018 | FIS winter certificate used here, 2022 |
| --- | ---: | ---: |
| Longest inrun | 98.70 m | 97.80 m |
| Start area | 22.00 m, 35 steps | 20.80 m, 34 gates |
| Inrun width | 2.60 m | 2.65 m |
| Landing angles at P / L | 37.05° / 31.40° | 37.00° / 31.30° |

The FIS certificate prints h/n = 0.575. Its individual dimensions give 62.37 / 107.76 ≈ 0.579. The model preserves the published horizontal and vertical position of K. The archived national drawing provides the earlier dimensions and an upper landing width. [PZN archive, winter drawing on page 2](https://www.pzn.pl/uploaded_images/1626898778_1626861688pzn-zakopane-1-125-sn-2018-hs-140.pdf) · [FIS winter certificate](https://www.fis-ski.com/DB/v2/download/homologation/34895/certificate)
