# Flight Physics & Procedural Animation Overhaul

## Audyt istniejącego systemu

Projekt nie wymaga nowego silnika ani gotowych klipów animacyjnych. Istniejące elementy są fundamentem kolejnych etapów:

- `JumpSimulation` ma stały krok 120 Hz, interpolację snapshotów, log wejścia i zdarzeń oraz stany od `OnGate` do `Finished`/`Fall`.
- `AppLoop` sumuje względny ruch myszy z SDL3. Ruch zawodnika jest wielkością trwałą, a nie impulsem mnożonym przez czas klatki.
- `data/models/jumper.glb` zawiera jeden skin i 14 kości: Pelvis, Head, Left/RightThigh, Left/RightShin, Left/RightBoot, Left/RightSki, Left/RightArm i Left/RightForearm. Nie ma osobnych Spine, Chest, Neck, Shoulder, UpperArm, Ankle ani Root jako kości skinu.
- Hierarchia łączy uda, golenie, buty i narty oraz ramiona i przedramiona. `jumper_asset.cpp` mapuje rzeczywiste nazwy i inverse bind matrices; `athlete_skin.glsl` wykonuje skinning czterema wagami na GPU.
- `jumper.cpp` generuje pozę proceduralnie. Symulacja i renderer korzystają ze wspólnego rozwiązania IK obu nóg w `LegRig`.
- Aerodynamika korzysta ze wspólnej krzywej `CL`/`CD` i oblicza oddzielne obciążenia tułowia, lewej i prawej narty.
- Prognoza oraz pomiar kontaktu obejmują dziób, środek, wiązanie i tył obu nart.
- `sim/competition/` nie zawiera jeszcze implementacji sędziów; `fall_line_status()` dostarcza dla nich `Unverified`, `BeforeOrOn` lub `Passed`.

Model ma jedną siatkę i jeden skin, więc obecny loader nie odrzuca żadnej zawartej w GLB geometrii. Nie dodajemy pustych kości dla brakujących stawów. Ich funkcje trzeba rozwiązać w ramach istniejącej hierarchii albo przez osobną, prawidłowo ważoną migrację modelu.

## Etap 1 — fundament

Zakres ANIM-01 ogranicza się do potwierdzonej architektury, jednokrotnego zużycia względnego ruchu na klatkę, czułości i odwrócenia Y, zachowania ustawień przy restarcie oraz jawnego limitu substepów. Nie zmienia on współczynników aerodynamicznych ani zasad punktacji.

**Weryfikacja ANIM-01:** Windows Release CTest 3/3; testy myszy i symulacji obejmują 30/60/144/240 FPS. Aplikacja Zakopane przeszła 120 klatek Vulkan z zerem błędów walidacji i zerem aktywnych alokacji VMA po zamknięciu.

## Etap 2 — dynamika stawów

`joint_dynamics.hpp` dostarcza wspólne `JointSpec`, `JointState` i `update_joint`. Półimplikcyjny schemat najpierw ogranicza prędkość kątową, potem kąt; prędkość skierowana na zewnątrz jest zerowana po osiągnięciu ograniczenia. Nieprawidłowe lub nieskończone konfiguracje są odrzucane.

W ANIM-02 `JumperPose` otrzymał stan `angle/angularVelocity` dla pięciu kontrolerów. `bodyLean` jest znormalizowanym wejściem ciała, a pozostałe kąty są w radianach. Renderer nadal korzysta z 14 rzeczywistych kości modelu.

| Kontroler | Sztywność / tłumienie | Ograniczenie | Maks. prędkość |
| --- | ---: | ---: | ---: |
| Pochylenie ciała | 70 / 16 | −1…1 (znormalizowane) | 3,5/s |
| Biodra | 65 / 15 | −0,8…0,8 rad | 3 rad/s |
| Kolana | 80 / 17 | 0…0,9 rad | 4 rad/s |
| Szyja | 55 / 14 | −0,45…0,45 rad | 2,5 rad/s |
| Ramiona | 60 / 15 | −0,7…0,7 rad | 3 rad/s |

Są to prototypowe parametry gry. Biodra i kolana wpływają na nogi, szyja kompensuje pochylenie głowy, a ramiona zachowują osobny stan. Snapshoty interpolują zarówno kąt, jak i prędkość.

## ANIM-03 — wiązania i kontakt

`SkiRig` opisuje układ współrzędnych wspólny dla symulacji i modelu GLB. Od wiązania do tyłu narty jest 1,025 m, a do dziobu 1,425 m. But i narta obracają się razem. Przy otwieraniu V stopy rozchodzą się na boki, dzięki czemu tyły nart zachowują odstęp. Płaszczyzna zgięcia każdej nogi obraca się w kierunku kostki, a rozstaw bioder pozostaje stały. Oś kostki pozostaje 9 cm nad osią narty. Wysunięcie jednej stopy względem drugiej ma limit 30 cm, a połówka kąta V ma limit 0,40 rad. Przed rozwiązaniem IK miednica trafia w zasięg obu nóg. Udo zachowuje 45 cm, goleń 43 cm.

W każdym kroku lotu symulacja sprawdza tor środka i obu krawędzi w czterech przekrojach każdej narty. Najwcześniejszy kontakt wyznacza czas lądowania. Pomiar korzysta ze środka między wiązaniami w tym samym ułamku kroku. Przesunięcie punktu kontaktu jest interpolowane na tym samym odcinku co kolizja.

Dla każdej pozy, również interpolowanej, `support_lift` znajduje ekstrema odstępu między obrysem ślizgu i profilem Hermite’a. Pionowa korekta obejmuje cały model i nie przesuwa miejsca pomiaru. Prostokątny obrys ślizgu zachowuje mały zapas przy zaokrąglonych końcach i krawędziach.

## ANIM-04 — wybicie i lot

Wyprost nóg rozpoczyna się przy wybiciu. Po oderwaniu sprężyna `flightBlend` podąża za kwadratem wyprostu (sztywność 110, tłumienie 20, zakres 0–1, maksymalna prędkość 4/s). Wraz z przejściem do lotu skoczek obniża tułów i otwiera narty. Mysz i W/S sterują docelowym pochyleniem ciała. Głowa, barki i łokcie mają ograniczony zakres ruchu. A/D zmienia przechył, a Q/E reguluje szerokość V.

Wspólny układ wiązań podąża za kierunkiem ruchu względem powietrza z dodatkiem 0,28 rad, a przy przygotowaniu do lądowania za nachyleniem zeskoku. Limit prędkości zmiany nachylenia tego układu to 1,8 rad/s. `torso_angle` wyznacza położenie tułowia zarówno dla modelu GLB, jak i dla obliczeń sił.

**Weryfikacja** obejmuje kontakt przy 80 m/s, wypukły zeskok, długości nóg i położenie wierzchołków GLB podczas telemarku i upadku. Testy lotu sprawdzają stopniowy wyprost, otwarcie V, późną korektę oraz zmianę sił i zasięgu po agresywnym pochyleniu przez pierwsze 90 kroków.

## ANIM-05 — niezależne narty i aerodynamika

**Parametry prototypowe, niekalibrowane.** Tabela opisuje model gry. Każda narta przechowuje trzy kąty i trzy prędkości kątowe względem układu wiązań. Indeks 0 oznacza lewą nartę, a 1 prawą. Kolejność obrotów to yaw, pitch, roll. Dodatni yaw otwiera lewą nartę, ujemny otwiera prawą.

| Oś | Bezwładność (kg·m²) | Sztywność (N·m/rad) | Tłumienie (N·m·s/rad) | Kąt (rad) | Maks. prędkość (rad/s) |
| --- | ---: | ---: | ---: | --- | ---: |
| Pitch | 1,05 | 230 | 19 | ±0,20 | 2,4 |
| Yaw | 1,10 | 400 | 31 | 0…0,40 na zewnątrz | 2,8 |
| Roll | 0,07 | 45 | 2,4 | ±0,22 | 3,5 |

Przy każdym kroku 120 Hz symulacja wyznacza lokalną prędkość powietrza względem narty. Uwzględnia wiatr, ruch postępowy i prędkość obrotową w środku parcia. Przyjęty środek parcia leży 5,5 cm przed kostką i 9,5 cm poniżej niej w osiach narty. Kąt natarcia wynika z rzutów prędkości względem powietrza na cięciwę i normalną narty. Składowa wzdłuż szerokości wpływa na opór. Siła nośna zależy od kwadratu prędkości w płaszczyźnie cięciwy i normalnej.

Tułów wykorzystuje 30% powierzchni odniesienia 0,65 m², a każda narta po 35%. Symulacja sumuje trzy wektory siły nośnej i trzy wektory oporu. Moment względem kostki wynika z iloczynu wektorowego ramienia i siły działającej na nartę. Jego rzut na każdą oś trafia do równania ruchu tej osi.

```text
I × przyspieszenie kątowe = K × (kąt docelowy − kąt) − D × prędkość kątowa + moment
```

Wychylenia po zmianie sterowania wynikają z bezwładności i tłumienia. Q/E ustala docelową szerokość V. A/D zmienia przechył i różnicuje cele obu nóg. Mysz nadal steruje ciałem. F3 pokazuje dwa kąty natarcia oraz sumaryczne siły. Pierwsza narta, która dotknie śniegu, wyznacza chwilę oceny obu nart.

Testy obejmują bilans sił, impuls działający na jedną nartę, wygaszanie drgań, wiatr boczny w obu kierunkach, skrajne obciążenia, zgodność IK z kolizją i interpolację przy 30/60/144/240 FPS.

## ANIM-06 — przygotowanie do lądowania i telemark

W każdym kroku lotu `predicted_landing()` podaje czas do przewidywanego kontaktu, punkt na śniegu, normalną, prędkość wzdłuż normalnej i indeks narty. Prognoza sprawdza sześć odcinków po 0,1 s na profilu skoczni. Na czas prognozy zachowuje bieżące przyspieszenie i orientację obu nart. Poza zasięgiem prognozy lub szerokością stoku wynik jest pusty. Pomiar odległości i ocena lądowania nadal korzystają z rzeczywistej kolizji w kroku 120 Hz.

Po komendzie gracza skoczek zamyka V, podnosi tułów i rozkłada ramiona. W miarę zbliżania się do zeskoku przenosi biodra nad stopy i zostawia do 9 cm dodatkowego zapasu ugięcia. Narty uwzględniają nachylenie przewidywanego miejsca kontaktu z korektą do ±0,06 rad względem bieżącego profilu. Wczesne przygotowanie wpływa na siły aerodynamiczne. Przy późnym przygotowaniu może zabraknąć czasu na zamknięcie nart lub zmianę ustawienia stóp.

Przy kontakcie `LegRig` wyznacza przesunięcie kostek wzdłuż stoku i zapas ruchu miednicy do osiągnięcia granicy zgięcia pierwszego kolana. Telemark wymaga co najmniej 13,5 cm wysunięcia wybranej stopy. Przy lądowaniu obunóż dopuszczalna różnica wynosi 5 cm. Obie narty muszą spełniać [warunki lądowania](jump-simulation.md#landing-and-outrun-phys-05).

**Parametry prototypowe, niekalibrowane.** Maksymalne obniżenie miednicy wynosi 32 cm, a minimalna odległość między biodrem i kostką przy amortyzacji wynosi 36 cm. Odpowiedź krytycznie tłumiona ma postać `x(t) = v · t · exp(−ωt)`, gdzie `ω = 10,5 s⁻¹`. Prędkość uderzenia wzdłuż normalnej przeliczamy na ruch w osi pionowej wiązań. Maksymalne ugięcie następuje po około 95 ms. Jeśli potrzebny ruch przekracza zakres IK, skoczek upada. Przy udanym telemarku utrzymuje wykrok przez fazę obciążenia, a następnie zsuwa stopy.

Testy obejmują prognozę obu nart, wybór nogi, zmianę na lądowanie obunóż, zbyt szerokie V, wpływ oporu na zasięg, ugięcie i powrót nóg oraz ciągłość łokci. Aby odtworzyć próbę Vulkan, ustaw `SKI_VK03_FRAMES=1300` i `SKI_ANIM06_TELEMARK=1`, następnie uruchom `skoki_app.exe data/hills/zakopane.json --easy`. W tym teście aplikacja wysyła komendę telemarku, gdy do prognozowanego kontaktu zostaje najwyżej 0,32 s.

## ANIM-07 — pogoda, trudność, AI i powtórki

**Wiatr.** `WindField` łączy bazową prędkość powietrza z dwoma ciągłymi polami szumu. Skala podmuchów wynosi 40 m i 1,6 s, a turbulencji 6 m i 0,24 s. Każda składowa korzysta z osobnego rzutu pozycji i klucza. Wartości węzłów wynikają z seeda oraz współrzędnych. Kolejność zapytań i liczba czujników nie wpływają na wynik. Opcjonalne strefy `Weather::shelters` wygaszają wiatr płynnie na obu końcach. Domyślna pogoda zachowuje stały wiatr z wcześniejszych prób. Seed pogody jest niezależny od rozmieszczenia drzew.

**Pomiar.** Symulacja próbkuje lokalny wektor raz na krok lotu i odejmuje go od prędkości skoczka. `WindMeasurement` korzysta z czujników umieszczonych 2 m nad profilem w środkach stref `windZones`. Jeśli skocznia nie definiuje stref, prototyp umieszcza trzy równoważne czujniki na 20%, 50% i 80% poziomego zakresu zeskoku. Wynik uwzględnia wagi stref i rzeczywisty czas lotu, także części kroków na progu i przy kontakcie. Wiatr pod narty jest dodatni. Szacowana korekta wynosi `−średnia × headFactor` dla wiatru pod narty lub `−średnia × tailFactor` dla wiatru w plecy. Korekta trafia do telemetrii. Pełne zasady zaokrąglania i punktacji należą do RULE-01/02.

**Sterowanie.** `JumpRun` stosuje kontroler co 1/120 s. Arcade pomaga utrzymać kierunek, zmniejsza czułość pochylenia i przymyka V. Gdy do kontaktu zostaje najwyżej 0,22 s i zawodnik nie wybrał sposobu lądowania, kontroler próbuje ustawić narty równolegle. Simulation wprowadza słabszą korektę balansu i pochylenia. Hardcore zachowuje surowe komendy w zakresie od −1 do 1. AI dobiera moment wybicia, koryguje odchylenie od osi skoczni i korzysta z prognozy kontaktu. Umiejętności i presja skalują błąd sterowania. Parametry aerodynamiki i impulsu pozostają wspólne. Rozkład błędów AI oraz parametry wiatru są prototypowe i niekalibrowane.

**Zapis.** Plik CBOR ma wersję formatu 1 i wersję fizyki 7. Zawiera identyfikator i rewizję skoczni, konfigurację, belkę, seed, poziom trudności, źródło sterowania, zdarzenia i komendy po wspomaganiu. Każdy krok lotu zapisuje lokalny wiatr i odczyt czujników. Próbki ruchu obejmują pozycję, prędkość, stan skoczka, kąty i prędkości stawów obu nart oraz pozostałe parametry animacji. Powstają z częstotliwością 30 Hz, dodatkowo przy zmianach stanu i na końcu próby. Podczas odtwarzania renderer interpoluje zapisane próbki. Symulacja odtwarza wejścia i pogodę, sprawdza zgodność przejść i odrzuca brakujące dane wiatru. Niezgodna rewizja skoczni lub wersja formatu bądź fizyki blokuje odczyt.

Klucz wyniku obejmuje skocznię, jej rewizję, tryb oraz `ai` albo `player`. Zapis rozróżnia kategorie prób. Trwały ranking i kwalifikacja rekordów pozostają w zakresie RANK-07. Próby z tym samym wejściem, seedem i konfiguracją można porównać w [CLI](jump-simulation.md#input-recording).

## ANIM-08 — debug HUD, konfiguracja i końcowa walidacja

F3 otwiera telemetryczny HUD tylko do odczytu: fazę i czas skoku, prędkość i wysokość, kąty natarcia, siły, stawy, osobne kąty i przepływy obu nart, momenty, wiatr, prognozę oraz rzeczywisty kontakt. Renderer nie modyfikuje symulacji.

`data/physics/standard.json` i `thin-air.json` mają wersję schematu, identyfikator i rewizję. `--physics FILE` wczytuje profil, **F5** ponownie czyta aktywny plik, a **F6** wraca do konfiguracji wbudowanej. Zmiana profilu rozpoczyna czystą próbę i jest częścią klucza wyniku.

`tools/validate_animation.ps1` uruchamia trzy geometrie i cztery częstotliwości klatek. Izoluje `VK_IMPLICIT_LAYER_PATH` od zewnętrznych overlayów, ale pozostawia aktywne sprawdzanie błędów aplikacji. Wariant `-Capture` dodatkowo zapisuje trzy świeże klatki dla każdego przebiegu.

```powershell
powershell -ExecutionPolicy Bypass -File tools/validate_animation.ps1 -Capture
```

Walidacja zakończyła się 12/12 przebiegów w obu wariantach, wszystkie zakończone `Finished`, z zerem błędów walidacji i zerem aktywnych alokacji VMA. 36 zrzutów było świeżych; ręcznie sprawdzono kontakt na każdej geometrii. Standardowe CTest przeszło 3/3. Hash CBOR jest identyczny dla czterech FPS w ramach każdej skoczni:

| Skocznia | SHA-256 |
| --- | --- |
| Normalna | `B017ED7C2388BD6C4E5C0AE37D1955092BFED35147CD1818A23847D405012214` |
| Duża — Zakopane | `2167BFDB823987D43DC4D159E7070ED8716FB265D96850BB58210FE26E16DA31` |
| Mamucia | `2C3FE977AC625805BCB4189F38C778FC490E1E0454D9CF58BC51988A2B2B9012` |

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
