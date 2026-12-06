# Flight Physics & Procedural Animation Overhaul

## Audyt istniejącego systemu

Projekt nie wymaga nowego silnika ani gotowych klipów animacyjnych. Istniejące elementy są fundamentem kolejnych etapów:

- `JumpSimulation` ma stały krok 120 Hz, interpolację snapshotów, log wejścia i zdarzeń oraz stany od `OnGate` do `Finished`/`Fall`.
- `AppLoop` sumuje względny ruch myszy z SDL3. Ruch zawodnika jest wielkością trwałą, a nie impulsem mnożonym przez czas klatki.
- `data/models/jumper.glb` zawiera jeden skin i 14 kości: Pelvis, Head, Left/RightThigh, Left/RightShin, Left/RightBoot, Left/RightSki, Left/RightArm i Left/RightForearm. Nie ma osobnych Spine, Chest, Neck, Shoulder, UpperArm, Ankle ani Root jako kości skinu.
- Hierarchia łączy uda, golenie, buty i narty oraz ramiona i przedramiona. `jumper_asset.cpp` mapuje rzeczywiste nazwy i inverse bind matrices; `athlete_skin.glsl` wykonuje skinning czterema wagami na GPU.
- `jumper.cpp` generuje pozę proceduralnie i stosuje analityczną IK dla nóg przy siadzie i telemarku. Nie jest to jeszcze pełny system ograniczeń anatomicznych ani dynamiki stawów.
- Aerodynamika używa prędkości względem powietrza, kąta natarcia i interpolowanej krzywej `CL`/`CD`. Jest to wspólny, uproszczony model gry, bez osobnych momentów i dynamiki obu nart.
- Kontakt obejmuje oba końce każdej narty. Przewidywanie czasu kontaktu, środkowe punkty nart i osobne turekcje ciała/nart pozostają do rozbudowy.
- `sim/competition/` nie zawiera jeszcze implementacji sędziów; `fall_line_status()` dostarcza dla nich `Unverified`, `BeforeOrOn` lub `Passed`.

Model ma jedną siatkę i jeden skin, więc obecny loader nie odrzuca żadnej zawartej w GLB geometrii. Nie dodajemy pustych kości dla brakujących stawów. Ich funkcje trzeba rozwiązać w ramach istniejącej hierarchii albo przez osobną, prawidłowo ważoną migrację modelu.

## Etap 1 — fundament

Zakres ANIM-01 ogranicza się do potwierdzonej architektury, jednokrotnego zużycia względnego ruchu na klatkę, czułości i odwrócenia Y, zachowania ustawień przy restarcie oraz jawnego limitu substepów. Nie zmienia on współczynników aerodynamicznych ani zasad punktacji.

**Weryfikacja ANIM-01:** Windows Release CTest 3/3; testy myszy i symulacji obejmują 30/60/144/240 FPS. Aplikacja Zakopane przeszła 120 klatek Vulkan z zerem błędów walidacji i zerem aktywnych alokacji VMA po zamknięciu.

## Etap 2 — dynamika stawów

`joint_dynamics.hpp` dostarcza wspólne `JointSpec`, `JointState` i `update_joint`. Półimplikcyjny schemat najpierw ogranicza prędkość kątową, potem kąt; prędkość skierowana na zewnątrz jest zerowana po osiągnięciu ograniczenia. Nieprawidłowe lub nieskończone konfiguracje są odrzucane.

`JumperPose` przenosi pełny stan `angle/angularVelocity` dla pięciu kontrolerów. `bodyLean` jest znormalizowanym wejściem ciała, a pozostałe kąty są w radianach. Renderer nadal korzysta z 14 rzeczywistych kości modelu.

| Kontroler | Sztywność / tłumienie | Ograniczenie | Maks. prędkość |
| --- | ---: | ---: | ---: |
| Pochylenie ciała | 70 / 16 | −1…1 (znormalizowane) | 3,5/s |
| Biodra | 65 / 15 | −0,8…0,8 rad | 3 rad/s |
| Kolana | 80 / 17 | 0…0,9 rad | 4 rad/s |
| Szyja | 55 / 14 | −0,45…0,45 rad | 2,5 rad/s |
| Ramiona | 60 / 15 | −0,7…0,7 rad | 3 rad/s |

Są to prototypowe parametry gry, a nie pomiary biomechaniczne. Biodra i kolana wpływają na nogi, szyja kompensuje pochylenie głowy, a ramiona zachowują osobny stan. Snapshoty interpolują zarówno kąt, jak i prędkość. Rozdzielenie aerodynamiki ciała i obu nart oraz usunięcie bezpośredniego wpływu wejścia na docelowy pitch nart należą do ANIM-04/05.

Następne etapy nie są oznaczone jako ukończone: mocowanie IK, płynne wybicie i styl V, niezależne narty, momenty aerodynamiczne, przewidywanie lądowania, pogoda, AI, powtórki, konfiguracja i rozbudowany debug HUD.

## Źródła i założenia

- [Khronos glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html) — skiny, wagi, hierarchia i inverse bind matrices.
- [SDL3 keyboard and mouse](https://wiki.libsdl.org/SDL3/FrontPage) — zdarzenia względnego ruchu i tryb relative mouse.
- [Ozz two-bone IK](https://guillaumeblanc.github.io/ozz-animation/samples/two_bone_ik/) — referencja analitycznego IK bez iteracyjnego rozciągania kończyn.
- [Barnes, Tuplin i Walker, Flight dynamics of ski jumping](https://doi.org/10.1177/17543371221111625) — wpływ postawy na siły aerodynamiczne.
- [Optimization of Ski Attitude for the In-Flight Aerodynamic Performance of Ski Jumping](https://pmc.ncbi.nlm.nih.gov/articles/PMC9495398/) — zmiana postawy w fazie lotu i zależność sił od kątów.
- [Marqués-Bruna i Grimshaw, aerodynamic stability in pitch](https://onlinelibrary.wiley.com/doi/abs/10.1002/jst.84) — kontekst momentów i stateczności podłużnej.
- [Aerodynamic stability in roll and yaw](https://elmi.hbku.edu.qa/en/publications/mechanics-of-flight-in-ski-jumping-aerodynamic-stability-in-roll--2/) — kontekst stateczności bocznej i kierunkowej.

Źródła uzasadniają strukturę modelu, ale nie dostarczają automatycznie współczynników dla tej gry. Obecne i przyszłe parametry prototypowe wymagają osobnej kalibracji i nie są przedstawiane jako pomiary rzeczywistego zawodnika.

**Weryfikacja ANIM-02:** Windows Release CTest 3/3; 53 przypadki `ski_sim_tests` i 51 `ski_render_tests` przechodzą. Testy sterownika obejmują płynny start, zbieżność, ograniczenia i 30/60/144/240 FPS. Aplikacja Zakopane przeszła 240 klatek Vulkan bez błędów walidacji i bez aktywnych alokacji VMA; dodatkowy zrzut z fazy lotu potwierdził spójność nóg, nart, tułowia i głowy.
