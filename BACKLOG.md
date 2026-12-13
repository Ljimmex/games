# Backlog Produkcyjny — NordLeap

Backlog opracowany na podstawie [01_Skoki_narciarskie_Dokumentacja_projektu (2).pdf](01_Skoki_narciarskie_Dokumentacja_projektu%20(2).pdf) oraz [02_Skoki_narciarskie_Roadmap.pdf](02_Skoki_narciarskie_Roadmap.pdf) (wydanie bazowe 1.0 z 29.11.2026, aktualizacja planu 1.2 z 30.11.2026).
**Zasada pracy:** jedno zadanie = mały commit + test + dowód ukończenia (log, zrzut ekranu lub wynik CLI). Nie rozpoczynaj zadania z niespełnioną zależnością.

---

## Przegląd Epików i Kamieni Milowych

**Rewizja planu 1.2.** Karty poniżej należą do epiku wskazanego przez nagłówek. Pole celu opisuje potrzebę gracza lub systemu, zakres łączy wymagania funkcjonalne i techniczne. S/M/L to złożoność względna (jedna granica modułu / integracja / praca wielosystemowa). DoD każdej nowej karty wymaga spełnienia kryterium akceptacji, przejścia wskazanego testu i dołączenia wyniku do commitu. Szczegółowe kontrakty są na s. 16–22 dokumentu 01, harmonogram i przypadki T01–T34 od s. 16 dokumentu 02. Projekt kariery reprezentacyjnej znajduje się na s. 23–28 dokumentu 01. Kolejność prac i przypadki K01–K17 opisano na s. 21–23 dokumentu 02. Podzadania oznaczone sufiksem liczbowym dziedziczą epik, priorytet P1, zależności i DoD karty. Każde ma własny warunek odbioru i test. Kartę można zamknąć po odbiorze wszystkich jej podzadań.


| Kamień milowy | Epik / Etap | Priorytet | Szacunek (1 os.) | Główne wyjście |
| :--- | :--- | :--- | :--- | :--- |
| **Fundament** | E0–1: Środowisko i pierwsza klatka | P0 | 2–4 tyg. | Czysty build Win/Linux, stabilny Vulkan 1.3, testy `ski_sim` bez GPU |
| **Fundament** | E2: Generator skoczni | P0 | 5–9 tyg. *(z E3)* | Profil 2D/3D, kolizje i pomiar z jednego źródła |
| **Fundament** | E3: Pierwszy grywalny skok | P0 | *(razem z E2)* | Powtarzalny skok 120 Hz od belki do wybiegu + kalibracja |
| **MVP** | E4: Punktacja, pogoda i jury | P0 | 4–7 tyg. *(z E5)* | `ScoringEngine`, `WindField`, `GateService`, `StartController` w CLI |
| **MVP** | E5: HUD i MVP | P0 | *(razem z E4)* | Renderer 2D, menu, HUD, dźwięk, testy na 5 graczach |
| **Vertical Slice** | E6–7: Konkurs indywidualny, AI i replay | P0 | 4–7 tyg. | Pełny weekend zawodów z botami headless i odtwarzaczem replay |
| **Wersja 1.0** | E8: Duety, drużyny, KO i High Five | P1 | 6–11 tyg. *(z E9)* | Strategie formatów drużynowych, par KO, grup, MŚ/lotów |
| **Wersja 1.0** | E9: Puchary, rankingi i limity | P1 | *(razem z E8)* | `RankingLedger`, `QuotaService`, WRL/CRL/ICRL, kalendarz 2026/27 |
| **Wersja 1.0** | E10: Kariera i trwały zapis | P1 | 11–21 tyg. *(z E11)* | SQLite z migracjami, powołania, rotacje i tryby kariery skoczka, trenera i obserwatora |
| **Wersja 1.0** | E11: Edytor, skocznie i oprawa | P1 | *(razem z E10)* | `Hill Editor`, biblioteka obiektów, art kit low-poly, mody, LOD |
| **Wersja 1.0** | E12: Audyt zgodności FIS 2026/27 | P1 | 5–9 tyg. *(z E13)* | Weryfikacja z min. 10 oficjalnymi protokołami FIS |
| **Wersja 1.0** | E13: QA, optymalizacja i publikacja | P1 | *(razem z E12)* | 1000 konkursów headless, ASan/UBSan, 60 FPS @ 1080p, paczki Win/Linux |
| **Po premierze** | E14: Funkcje sieciowe i warsztat | P2 | Osobny projekt | Serwer autorytatywny, ligi online, warsztat modów |

---

## E0–1: Środowisko i pierwsza klatka (P0)

> [!IMPORTANT]
> Biblioteka `ski_sim` (`sim/*`) nie może linkować Vulkan ani SDL. Granica modułów musi istnieć od pierwszego commita.

- [x] **ENV-01 — Inicjalizacja repozytorium i CMake** `P0` · *Sesja 01* ✅ 29.11.2026
  - **Zakres:** Utwórz strukturę katalogów (`app/`, `engine/platform/`, `engine/render/`, `engine/scene/`, `sim/hill/`, `sim/physics/`, `sim/competition/`, `sim/career/`, `data/`, `tools/`, `tests/`), `CMakeLists.txt`, `CMakePresets.json` (Debug/Release), manifest zależności z zablokowanymi wersjami (`vcpkg`: SDL3, Vulkan-Hpp, VMA, GLM, fastgltf, stb, miniaudio, nlohmann-json, sqlite3, Catch2, Dear ImGui), `.gitignore` i CI (Windows + Linux).
  - **DoD:** `cmake -S . -B build -G Ninja` i `ctest` przechodzą z pustym testem `ski_sim` na Windows i Linux (lub w CI).
- [x] **PLAT-01 — Okno SDL3 i pętla główna (`AppLoop`)** `P0` · *Zależy od: ENV-01* · *Sesja 02* ✅ 29.11.2026
  - **Zakres:** Inicjalizacja SDL3 w `engine/platform/`, obsługa zdarzeń klawiatury/myszy/kontrolera, zamknięcie okna, minimalizacja i resize.
  - **DoD:** Okno otwiera się i zamyka bez wycieków pamięci i błędów ASan.
- [x] **VK-01 — Kontekst Vulkan 1.3 i wybór GPU** `P0` · *Zależy od: PLAT-01* · *Sesja 03* ✅ 29.11.2026
  - **Zakres:** `VkInstance`, `debug messenger` (validation layers), `surface`, wybór `physical device` oraz kolejek `graphics` i `present`, weryfikacja Vulkan 1.3 (`dynamicRendering`, `synchronization2`). Nie kopiuj bezwarunkowo kodu specyficznego dla Vulkan 1.4.
  - **DoD:** Log startowy wypisuje wybrany układ GPU i obsługiwane funkcje 1.3 bez błędów walidacji.
- [x] **VK-02 — Logical device, swapchain i obsługa resize** `P0` · *Zależy od: VK-01* · *Sesja 04* ✅ 29.11.2026
  - **Zakres:** Logical device, swapchain, image views, obsługa `OUT_OF_DATE`/`SUBOPTIMAL`, czekanie na zasoby w użyciu przed przebudową, obsługa okna o zerowym rozmiarze (minimalizacja).
  - **DoD:** 100 szybkich zmian rozmiaru i minimalizacji okna bez awarii ani błędów validation layers.
- [x] **VK-03 — Synchronizacja klatek i czyszczenie ekranu** `P0` · *Zależy od: VK-02* · *Sesja 05* ✅ 29.11.2026
  - **Zakres:** Command pool/buffers, 2 klatki w locie, `fence` per frame, semafory `acquire`/`present` (present semaphores per swapchain image), kolejka bezpiecznego zwalniania zasobów GPU po zakończeniu użycia, logger i debug names.
  - **DoD:** Stabilne czyszczenie koloru przez `dynamicRendering` i `synchronization2`.
- [x] **VK-04 — Pipeline SPIR-V i pierwszy trójkąt** `P0` · *Zależy od: VK-03* · *Sesja 06*
  - **Zakres:** Kompilacja shaderów do SPIR-V, podstawowy pipeline graficzny, render pierwszego trójkąta.
  - **DoD:** Trójkąt widoczny na ekranie, zero błędów validation layers, poprawny zrzut w RenderDoc.
  - **Weryfikacja (29.11.2026):** Radeon RX 6950 XT, Windows Debug. 120 klatek i 100 cykli resize/minimize bez błędów walidacji. Klatka 30 odtworzona w RenderDoc 1.47, pomarańczowy trójkąt widoczny w rozdzielczości 1280×720.
- [x] **VK-05 — VMA, bufory i sześcian z depth test** `P0` · *Zależy od: VK-04* · *Sesja 07*
  - **Zakres:** Integracja VMA, staging upload, vertex/index buffer, depth buffer, uniform buffer dla macierzy kamery.
  - **DoD:** Obracający się sześcian z poprawnym depth testem, brak wycieków w VMA przy zamykaniu.
  - **Weryfikacja (30.11.2026):** Linux Debug, RADV Renoir, 120 klatek i 100 cykli resize/minimize. Zero błędów walidacji i asercji VMA przy zamykaniu.
- [x] **SCN-01 — Kamera swobodna i macierze GLM** `P0` · *Zależy od: VK-05* · *Sesja 08*
  - **Zakres:** Kamera w `engine/scene/` oparta na GLM, podpięta pod input z `engine/platform/`.
  - **DoD:** Swobodny lot kamerą po scenie z sześcianem; 10 minut stabilnej pracy w Debug z validation layers.
  - **Weryfikacja (30.11.2026):** Linux Debug, RADV Renoir. Automatyczne wejście W/S przez 600 s, 36 022 klatki, aktywna warstwa Khronos bez błędów walidacji. Testy jednostkowe sprawdzają ruch po przekątnej i obrót myszą.

- [x] **VK-06 — Bufor oznaczeń 3D** `P0` · *Zależy od: VK-05* · *Złożoność: M*
  - **Cel:** Aktualizować kilka pasów w klatce bez ponownego uploadu skoczni.
  - **Zakres:** Wydziel mały bufor VMA na slot klatki. Zachowaj depth test, ograniczony bias i zasłanianie przez obiekty.
  - **DoD / akceptacja:** Zmiana jednego pasa pozostawia bufory terenu i liczbę jego uploadów bez zmian.
  - **Testy:** Capture Vulkan z dwiema klatkami w locie, resize i teardown.
  - **Weryfikacja (30.11.2026):** Windows Debug, Radeon RX 6950 XT. W 120 klatkach z edycją jednego pasa teren wysłano raz. Po wypełnieniu obu slotów aktualizowano po jednym pasie na klatkę. W RenderDoc klatki 30 i 65 użyły różnych buforów pasów oraz tych samych buforów wierzchołków i indeksów terenu. 100 cykli resize/minimize bez błędów walidacji, 0 alokacji VMA po zamknięciu.
- [x] **VK-07 — Instancje i wspólne materiały** `P1` · *Zależy od: VK-05* · *Złożoność: M*
  - **Cel:** Rysować wiele kopii jednego drzewa lub sektora widowni.
  - **Zakres:** Pula transformacji i wariantów materiału, wspólna siatka, batching i atlas. Zasoby instancji zwalniane po fence.
  - **DoD / akceptacja:** Liczba wywołań zależy od partii i materiałów, a nie od liczby kibiców.
  - **Testy:** Porównanie 1 i 1000 instancji, przeładowanie sceny pod walidacją VMA.
  - **Weryfikacja (30.11.2026):** RenderDoc potwierdził w obu wariantach 22 wywołania rysowania całej sceny K60, w tym jedno dla drzew z jednym materiałem (1 lub 1000 instancji). Przeładowanie K30 → K60 na tym samym urządzeniu i 120 klatek ze zmianami liczebności 0/1/1000 przeszły bez błędów walidacji. Po zwolnieniu każdej sceny VMA raportował 0 aktywnych alokacji.

---

## E2: Generator skoczni (P0)

> [!NOTE]
> **Nie teraz:** Nie importuj kilkudziesięciu skoczni ani nie buduj graficznego edytora przed ustaleniem finalnego formatu JSON i metody pomiaru odległości.

- [x] **HILL-01 — Schemat `HillDefinition` JSON i walidator** `P0` · *Zależy od: ENV-01* · *Sesja 09*
  - **Zakres:** Struktury w `sim/hill/`: układ prawoskrętny (`x` wzdłuż skoku, `y` w górę, `z` w poprzek, próg w `x=0, y=0`), osobne listy `inrun`, `landing`, `outrun` (`ProfilePoint`: `x, y, width, slope`), `Gate`, `WindZone`, `DistanceMarker`, parametry `k, hs, basePoints, pointsPerMeter, gateFactor, headFactor, tailFactor`, `homologationId`, `revision`, licencja i źródło. Test na fikcyjnym `test_hill.json`.
  - **DoD:** Walidator odrzuca niemonotoniczne `x`, rozłączone odcinki, nieciągłe styczne, brak źródła i błędne współczynniki. Testy przechodzą w `ski_sim` bez GPU.
  - **Weryfikacja (30.11.2026):** Linux Debug, 25 asercji HILL-01 bez GPU. Fikcyjny profil przechodzi walidację JSON Schema 2020-12. CTest: headless 1/1, konfiguracja z silnikiem 2/2.
- [x] **HILL-02 — Krzywe profilu i tablica długości najazdu** `P0` · *Zależy od: HILL-01*
  - **Zakres:** Implementacja `HermiteSpline` / odcinków analitycznych, obliczanie pochodnej (stycznej/kąta), szybkie wyszukiwanie odcinka po `x` oraz budowa tablicy przeliczeniowej długości łuku najazdu (`sInrunMeters`).
  - **DoD:** Ciągłość pozycji i stycznej na granicach odcinków; brak `NaN`; jednostkowe testy długości łuku.
  - **Weryfikacja (30.11.2026):** Linux Debug, 52 asercje w 5 testach HILL-02. Długość i odwzorowanie x ↔ s sprawdzone niezależnie dla prostej i paraboli. CTest: headless 1/1, z silnikiem 2/2.
- [x] **HILL-03 — Generator siatki `MeshData` (`tessellate`)** `P0` · *Zależy od: HILL-02, VK-05* · *Sesja 10*
  - **Zakres:** Próbkowanie profilu co 0,25–1 m, tworzenie przekrojów szerokości, triangulacja, normalne i UV w `MeshData` z oddzieleniem najazdu, progu, zeskoku i wybiegu (bez fałszywych połączeń powierzchni). Przekazanie do `RenderMesh`.
  - **DoD:** Wyrenderowany zeskok i rozbieg bez odwróconych trójkątów i dziur; wczytanie dwóch różnych profili JSON bez rekompilacji.
  - **Weryfikacja (30.11.2026):** Linux Debug, RADV Renoir. Ten sam plik wykonywalny wyrenderował K60 (580 trójkątów) i K30 (290 trójkątów) po 120 klatek. Test 100 cykli resize/minimize bez błędów walidacji Vulkan. CTest: headless 1/1, z silnikiem 2/2.
- [x] **HILL-04 — Kolizje profilu i kalibrowana mapa odległości** `P0` · *Zależy od: HILL-02*
  - **Zakres:** `SampleHeight(x)`, `SampleNormal(x)`, `swept collision` (przecięcie odcinka ruchu z krzywą profilu) oraz `DistanceAtContact` kalibrowane do oznaczeń pomiarowych/homologacyjnych (nie utożsamiane z poziomym `x`).
  - **DoD:** Przykładowe punkty pomiarowe zwracają dokładnie oczekiwaną odległość z pliku definicji; K i HS zgadzają się z danymi referencyjnymi.
  - **Weryfikacja (30.11.2026):** Linux Debug, 86 asercji w 5 testach HILL-04. Kontakt w punktach K i HS odtwarza odległości z obu fikcyjnych definicji JSON. Sprawdzono m.in. styczność, wielokrotne przecięcia w jednym kroku i krawędzie zeskoku. CTest: headless 1/1, z silnikiem 2/2.
- [x] **HILL-05 — Elementy wizualne skoczni i kamery** `P0` · *Zależy od: HILL-03, SCN-01*
  - **Zakres:** Pasy K/HS, znaczniki odległości, belki startowe, tory najazdowe, fall line oraz deterministyczne (ziarno RNG) prefaby otoczenia (bandy, schody, siatki, drzewa, wieże, trybuny). Dodanie kamery bocznej obok free camera.
  - **DoD:** Skocznia jest czytelna z kamery bocznej i wygląda identycznie przy tym samym ziarnie RNG.
  - **Weryfikacja:** Linux Debug, K60 i K30 po 120 klatek bez błędów walidacji Vulkan. Dwa zrzuty K60 z ziarnem 2027 są identyczne piksel po pikselu. CTest headless 1/1, z silnikiem 2/2.
- [x] **HILL-06 — Pierwsza realna skocznia referencyjna (Zakopane)** `P0` · *Zależy od: HILL-04, HILL-05*
  - **Zakres:** Wprowadzenie profilu Wielkiej Krokwi (K125 / HS140) na bazie dokumentacji homologacyjnej lub jawne oznaczenie profilu jako przybliżony przy braku pełnych danych.
  - **DoD:** Raport różnic i źródeł; poprawne K/HS, belki i kąty względem danych źródłowych.
  - **Rozszerzenie 1.1:** Pozyskaj także położenie sportowej fall line, zakres pomiaru i metadane pochodzenia. Przybliżenie oznacz w profilu.
  - **Wynik:** [Profil zimowy i raport źródeł](docs/hills/zakopane.md). Lokalna linia upadku znajduje się na U i jest oznaczona krzakami; do potwierdzenia pozostają granice oficjalnego pomiaru organizatora (`measurementRangeMeters=null`).
  - **Aktualizacja DSJ4:** Geometria korzysta z `Zakopane-HS140-POL-3666-v14.xml`: 92,42 m najazdu, R93, stół 6,75 m, belki co 0,54 m w poziomie, P105/K125/HS140 i wybieg wznoszący się o 7 m. Dodano import tarasu, konstrukcji i zimowych oznaczeń oraz proceduralny wariant stylistyczny dla K60.

- [x] **HILL-07 — Odwrotna mapa odległości** `P0` · *Zależy od: HILL-04* · *Złożoność: S*
  - **Cel:** Wystawić jedną konwersję metrów sportowych na przekrój zeskoku.
  - **Zakres:** Wynieś odwracanie kalibracji z markings w hill_scene.cpp. Zwracaj x, y, normalną, szerokość i status poza zakresem.
  - **DoD / akceptacja:** Znaczniki K60/K30 trafiają w punkty z JSON. Brak kalibracji ma jawny status.
  - **Testy:** Test punktów pomiarowych, interpolacji, końców zeskoku i celu na samym wybiegu.
  - **Wynik:** [Kontrakt API i opis mapowania](docs/hills/distance-mapping.md). `HillProfile::cross_section_at_distance()` analitycznie odwraca kalibrację używaną przez pomiar kontaktu, a generator pasków K/HS korzysta z tego samego wyniku.
  - **Weryfikacja (30.11.2026):** Windows Debug. Dokładne punkty K60/HS65, K30/HS34 oraz P109/K125/HS140, interpolacja wszystkich sąsiednich par, normalne i szerokości, końce fizycznego zakresu, cel na wybiegu, brak kalibracji i nieprawidłowe argumenty. CTest: headless 1/1, z silnikiem 2/2. Radeon RX 6950 XT: K60, K30 i Zakopane po 120 klatek, zero błędów walidacji i zero aktywnych alokacji VMA przy zamknięciu.
- [x] **HILL-08 — Wspólna warstwa linii** `P0` · *Zależy od: HILL-07, HILL-05, VK-06* · *Złożoność: M*
  - **Cel:** Użyć jednego opisu dla linii stałych i ruchomych.
  - **Zakres:** HillLineManager przekazuje HillLineRenderer deskryptory metryczne z właścicielem, stylem, etykietą i widocznością. Przenieś K/HS i kreski co 5 m, zachowaj fall line wybiegu.
  - **DoD / akceptacja:** Zmiana celu dotyka tylko jego geometrii. Nakładanie i cel poza zeskokiem mają jednoznaczną prezentację.
  - **Testy:** Zrzuty obu kamer z przeszkodą, wspólną pozycją i celem poza zakresem, brak zmian w kolizji.
  - **Wynik:** [Architektura, sterowanie i cztery zrzuty](docs/hills/line-layer.md). Stabilny slot target korzysta z VK-06; nakładanie ma deterministyczne odseparowanie bez wyłączania depth testu, a cel poza zakresem ma status i znak ostrzegawczy zamiast paska.
  - **Weryfikacja (30.11.2026):** Windows Debug, Radeon RX 6950 XT. Zrzuty kamery bocznej i swobodnej dla targetu na K oraz poza wybiegiem z przeszkodami sceny. Testy potwierdzają niezmienność pozostałych siatek i kolizji. Stres K60 120 klatek z jednym uploadem terenu; K30 i Zakopane z targetem K125 po 120 klatek. Zero błędów walidacji i zero aktywnych alokacji VMA. CTest: headless 1/1, z silnikiem 2/2.
- [x] **HILL-09 — Profil otoczenia i rejestr prefabów** `P1` · *Zależy od: HILL-05* · *Złożoność: M*
  - **Cel:** Opisać wygląd konkretnej skoczni niezależnie od jej rewizji sportowej.
  - **Zakres:** Opcjonalna referencja JSON do EnvironmentProfile, walidacja hillId, wersji, jednostek, seedów i identyfikatorów rejestru. Domyślna scena obsługuje stare pliki.
  - **DoD / akceptacja:** Zmiana wyłącznie wyglądu zachowuje ten sam pomiar i kategorię rekordu.
  - **Testy:** Migracja K60/K30 bez pola oraz odrzucenie błędnej referencji.
  - **Wynik:** [Format, rejestr i zasady migracji](docs/hills/environment-profiles.md). Zakopane używa zewnętrznego profilu z seedem 2027; K60/K30 zachowują stary format. Zmiana seeda zmienia tylko instancje drzew, bez zmiany terenu, linii, pomiaru, homologacji ani metadanych rekordów.
  - **Weryfikacja (30.11.2026):** Windows Debug. Testy błędnych ścieżek, hillId, wersji, rewizji, jednostek, seedów i rejestru oraz migracji K60/K30. Poprawna składnia 6 plików JSON. CTest: headless 1/1, z silnikiem 2/2. Radeon RX 6950 XT: K60, K30 i Zakopane z profilem zewnętrznym po 120 klatek, zero błędów walidacji i zero aktywnych alokacji VMA; Zakopane zachowało 13210 trójkątów.
- [x] **HILL-10 — Teren, strefy i wykluczenia** `P1` · *Zależy od: HILL-09* · *Złożoność: M*
  - **Cel:** Rozmieścić roślinność i zabudowę poza korytarzem sportowym.
  - **Zakres:** Generator wysokości i wielokątów z maską nachylenia, odległości, kamer i toru. Osobny strumień losowy na stabilne ID strefy.
  - **DoD / akceptacja:** Stały seed i profil dają ten sam układ. Dodanie strefy nie przestawia innych.
  - **Testy:** Hash zbioru instancji, test obrysu obiektów przy krawędziach, dwie kamery.
  - **Wynik:** [Strefy, maski i deterministyczne strumienie](docs/hills/environment-zones.md). Cztery strefy generują 38 drzew z kontrolą pełnego obrysu względem korytarza, toru, kamery, wieży i trybun. Dodanie strefy nie zmienia istniejących instancji, a wysokość otoczenia nie modyfikuje terenu ani kolizji sportowej.
  - **Weryfikacja (30.11.2026):** Windows Debug. Powtarzalne hashe, zmiana seeda, dodanie strefy na początku listy bez zmian starych wyników, odrzucenie obrysów na krawędach i wszystkie maski. Zrzuty kamery bocznej i swobodnej. CTest: headless 1/1, z silnikiem 2/2. Radeon RX 6950 XT: K60, K30 i Zakopane po 120 klatek oraz 38 instancji, zero błędów walidacji i zero aktywnych alokacji VMA.

---

## E3: Pierwszy grywalny skok (P0)

> [!NOTE]
> Fizyka MVP działa w płaszczyźnie pionowej z lekkim balansem bocznym (pełniejsze 3D w kolejnych iteracjach).

- [x] **PHYS-01 — Rdzeń pętli 120 Hz i maszyna stanów skoku** `P0` · *Zależy od: HILL-04*
  - **Zakres:** Stały krok `fixedDt = 1/120 s`, akumulator z `clamp(frameTime, 0.0, 0.25)`, produkcja niemutowalnych snapshotów i interpolacja do renderera, rejestracja inputu per tick. Stany: `OnGate → Inrun → Takeoff → Flight → Landing → Outrun → Finished` (+ `Fall` i `Cancelled`) ze zdarzeniami wejścia/wyjścia.
  - **DoD:** Symulacja działa niezależnie w CLI/testach (30/60/144 FPS dają wynik w przyjętej tolerancji dla tego samego inputu).
  - **Wynik:** [API i kontrakt czasu](docs/physics/jump-simulation.md). `JumpSimulation` i `ski_jump_cli` działają w buildzie headless bez SDL/Vulkan. Kinematyka poszczególnych faz jest jawnie przejściowa do PHYS-02–05; kontrakt ticków, snapshotów, zdarzeń i inputu jest gotowy.
  - **Weryfikacja (30.11.2026):** Windows Debug CTest 3/3, headless 2/2. CLI K60 dla 30/60/144 FPS zwraca identyczne `Finished`, tick 836, czas 6,966667 s i dystans 61,051068 m. Zakopane kończy w ticku 1005. Testy obejmują także clamp, input na tick, interpolację i stany terminalne.
- [x] **PHYS-02 — Fizyka najazdu i przejścia przez próg** `P0` · *Zależy od: PHYS-01*
  - **Zakres:** Pozycja `s` po krzywej najazdu, prędkość styczna `v`, przyspieszenie `g·sin(α) − μ·g·cos(α) − opór/m`, integracja półjawnym Eulerem. Belka ustawia początkowe `s`, nie gotową prędkość.
  - **DoD:** Wyższy numer belki (dłuższy najazd) daje wyższą prędkość na progu (w km/h) w identycznych warunkach.
  - **Weryfikacja:** Prędkość rośnie na każdej z 34 belek Zakopanego. Dla belek 13–15 wynosi kolejno 87,291, 87,622 i 87,951 km/h. [Model, parametry i komenda porównawcza](docs/physics/jump-simulation.md).
- [x] **PHYS-03 — Okno wybicia i sylwetka kinematyczna** `P0` · *Zależy od: PHYS-02*
  - **Zakres:** Okno czasowe wybicia (widoczne w trybie łatwym, ukryte w trudnym), impuls zależny od błędu czasowego i cech zawodnika, kinematyczna sylwetka skoczka i nart.
  - **DoD:** Idealne vs spóźnione wybicie daje wyraźnie inną trajektorię i odległość bez teleportacji.
  - **Weryfikacja:** Zakopane, belka 14, ta sama prędkość na progu 87,622 km/h. Po dodaniu aerodynamiki PHYS-04 skok bliski optimum daje 94,51 m, a spóźniony 36,50 m. [Model i procedura testu](docs/physics/jump-simulation.md#timing-the-takeoff-phys-03).
- [x] **PHYS-04 — Lot aerodynamiczny (`CL` / `CD`)** `P0` · *Zależy od: PHYS-03*
  - **Zakres:** Prędkość względem powietrza `u = v − W`, siły nośna i oporu z krzywych zależnych od kąta natarcia i rozstawu nart, grawitacja, ograniczenia i tłumienie balansu bocznego, `safeNormalize` i clamp prędkości.
  - **DoD:** Stabilny lot bez wybuchów numerycznych i `NaN` w skrajnych kątach natarcia.
  - **Weryfikacja:** Windows Debug CTest 3/3, headless 2/2. Testy objęły kąty od −180° do 180°, zerowy i odwrócony przepływ, skrajny wiatr i samoczynny powrót z przechyłu. Zakopane, belka 14: 79,69 m przy wietrze w plecy 3 m/s, 94,51 m w ciszy i 117,42 m pod narty 3 m/s; wszystkie przy 87,622 km/h na progu. Aplikacja 1600 klatek z walidacją synchronizacji bez błędów i bez aktywnych alokacji VMA. [Model i wyniki](docs/physics/jump-simulation.md#aerodynamic-flight-phys-04).
- [x] **PHYS-05 — Lądowanie, telemark, upadek i wybieg** `P0` · *Zależy od: PHYS-04*
  - **Zakres:** `swept collision` z profilem zeskoku i interpolacją czasu kontaktu; ocena prędkości normalnej, pochylenia i timingu telemarku (lądowanie telemarkiem, obunóż lub upadek); pomiar odległości z regulaminowym zaokrągleniem; hamowanie na wybiegu.
  - **DoD:** Brak przenikania przez zeskok przy dużych prędkościach; wykrycie linii upadku jako granicy oceny upadku.
  - **Rozszerzenie 1.1:** Udostępnij fakt lądowania, upadku i przekroczenia zweryfikowanej fall line. Brak danych sportowych musi być widoczny dla walidatora rekordów.
  - **Weryfikacja:** Windows Debug CTest 3/3, headless 2/2. Testy obejmują twarde lądowanie, błędne pochylenie, timing telemarku, zaokrąglenie odległości, hamowanie oraz upadek przed linią, na niej i za nią. Kontakt obejmuje cztery końce nart, absorpcję uderzenia i przewinięcie do `fall_settled()`. Zakopane, belka 14, cisza: 94,509189 m pomiaru i 94,5 m wyniku. [Model lądowania i próba CLI](docs/physics/jump-simulation.md#landing-and-outrun-phys-05).
- [x] **PHYS-06 — Sterowanie, kamery skoku i debug wykresy** `P0` · *Zależy od: PHYS-05, HILL-05*
  - **Zakres:** Mapowanie wejścia (Spacja: start/wybicie, mysz lub W/S: pochylenie, A/D: balans, przycisk: telemark), reset skoku, kamery (boczna, śledząca, z belki, TV), podstawowe animacje oraz okno Dear ImGui z wykresem `v`, wysokości, kąta natarcia i sił.
  - **DoD:** Gracz potrafi poprawić wynik po kilku próbach; 100 kolejnych skoków bez zawieszenia.
  - **Weryfikacja:** Seria 100 skoków z naprzemiennie spóźnionym i poprawnie wyczutym wybiciem. Testy obejmują odbicie zaraz po starcie, upadek na rozbieg, przelot nad progiem, wybór nogi do telemarku i lądowanie obunóż. CTest Windows Debug 3/3, headless 2/2. Próba Vulkan z wykresami przez 2100 klatek bez błędów walidacji. [Sterowanie i kamery](docs/physics/jump-simulation.md#jump-controls-cameras-and-telemetry-phys-06).
- [ ] **PHYS-07 — Kalibracja bazowa przy zerowym wietrze** `P0` · *Zależy od: PHYS-06, HILL-06*
  - **Zakres:** Seria pomiarowa dla skoczni bazowej przy `W = 0`: strojenie tarcia, impulsu wybicia i krzywych `CL`/`CD` pod prędkość na progu, wysokość nad zeskokiem, typowy zasięg i rozrzut z realnych raportów (nie pojedynczy rekord).
  - **DoD:** Udokumentowane parametry kalibracji w pliku konfiguracyjnym; brak zmian renderera przy strojeniu fizyki.

---

## E4: Punktacja, pogoda i jury (P0)

> [!NOTE]
> Cały silnik sportowy z tego etapu musi być przetestowany w CLI przed podpięciem do HUD.

- [ ] **RULE-01 — Wersjonowany `Ruleset` JSON** `P0` · *Zależy od: ENV-01*
  - **Zakres:** Definicja wersji zasad w JSON: tabela `m/K`, baza `60/120`, zasady not, rekompensat, `roundingPolicy`, limity, status zgodności (`VERIFIED`/`CUSTOM`) i referencje źródłowe.
  - **DoD:** Nieznana lub niekompletna reguła twardo blokuje uruchomienie trybu FIS.
- [ ] **RULE-02 — `ScoringEngine` i `ScoreBreakdown`** `P0` · *Zależy od: RULE-01, HILL-04*
  - **Zakres:** Przeliczanie `JumpFacts` + `HillDefinition` na `ScoreBreakdown` w całkowitych dziesiątych częściach punktu; oddzielne przechowywanie komponentów; brak zerowania osobno ujemnych rekompensat; obsługa remisów.
  - **DoD:** Test regresyjny K125 (135 m, noty 18/18,5/19/18/17,5, wiatr +0,8, skrócenie 0,5 m) zwraca `128,5` pkt (z odpowiednimi komponentami).
- [ ] **RULE-03 — `WindField` i osobny `WindMeasurement`** `P0` · *Zależy od: PHYS-04*
  - **Zakres:** Ciągłe w czasie i przestrzeni pole wektorowe (wiatr bazowy, podmuchy, turbulencja, strefy osłonięte, seed i historia próbek) dla fizyki lotu oraz niezależny system pomiarowy (czujniki, wagi, strefy, uśrednianie) dla punktacji i HUD.
  - **DoD:** Brak podwójnego wpływu wiatru na fizykę; deterministyczne odtworzenie wiatru z zapisanego seeda.
- [ ] **RULE-04 — `GateService` (jury vs trener)** `P0` · *Zależy od: RULE-02*
  - **Zakres:** Zarządzanie `refLength`, `juryLength`, `actualLength` w metrach najazdu; reguła, że trener może jedynie obniżyć belkę w czerwonej fazie; naliczanie dodatku trenera wyłącznie przy `distance >= 0.95 * hs` z zachowaniem niezależnego składnika jury.
  - **DoD:** Testy regresyjne na HS140 (`132,5 m` bez dodatku trenera vs `133,0 m` z dodatkiem), ujemna rekompensata za wydłużenie przez jury, odrzucenie wydłużenia przez trenera w trybie FIS.
- [ ] **RULE-05 — `StartController` i Jury AI** `P0` · *Zależy od: RULE-03, RULE-04*
  - **Zakres:** Maszyna świateł (czerwone, zielone, odliczanie, przerwanie resetujące procedurę), przyczyny przerw w logu, obsługa ręcznych komend jury oraz `Jury AI` (prognoza odległości i podmuchów, histereza, minimalny czas między zmianami belki, skoczkowie testowi po długiej przerwie, progi per event).
  - **DoD:** Przerwanie światła uniemożliwia oddanie skoku i resetuje procedurę; brak zapętlenia decyzji przy zmiennym wietrze.
- [ ] **RULE-06 — `JudgeService` i statusy skoku** `P0` · *Zależy od: RULE-02, PHYS-05*
  - **Zakres:** 5 sędziów oceniających lot, lądowanie (po linii upadku) i wybieg z potrąceniami i połówkami punktów, odrzucenie najwyższej i najniższej noty; obsługa statusów `DSQ`, `DNS`, `DNF` (upadek nie wymusza DSQ). Status `Passed` po przekroczeniu linii umożliwi pokazanie not i przejście do następnego skoku.
  - **DoD:** Testy jednostkowe odrzucania skrajnych not, potrąceń za brak telemarku/upadek oraz statusów.

- [ ] **RULE-07 — Migawka prognozy skoku** `P0` · *Zależy od: RULE-02, RULE-03, RULE-04, RULE-06* · *Złożoność: M*
  - **Cel:** Oszacować styl i obie rekompensaty z informacji dostępnych w danym takcie.
  - **Zakres:** Oddziel EstimationContext od JumpFacts. Pobierz aktualny pomiar wiatru, belkę serii, decyzje jury/trenera i wersję modelu stylu.
  - **DoD / akceptacja:** Na belce, najeździe i w locie prognoza reaguje na nowe dane. Wyniki oficjalne pozostają identyczne.
  - **Testy:** Zamrożenie zegara, różne przyszłe noty i próbki wiatru przy identycznym prefiksie zdarzeń.
- [ ] **RULE-08 — RequiredDistanceSolver** `P0` · *Zależy od: RULE-07* · *Złożoność: M*
  - **Cel:** Wyznaczyć pierwszy dopuszczalny pomiar spełniający porównanie punktowe.
  - **Zakres:** Uruchamiaj ScoringEngine na kandydatach z siatki pomiarowej rulesetu i punktem odniesienia danej serii. Przy każdym kandydacie ponownie policz warunek 95% HS i remisy.
  - **DoD / akceptacja:** Zwrócony pomiar spełnia warunek, żaden wcześniejszy go nie spełnia. Brak rozwiązania jest osobnym stanem.
  - **Testy:** Niezależna tabela kandydatów dla zera, obu znaków wiatru, zmian belek i granic zaokrąglenia.

- [ ] **RULE-09 — Macierz praw startu 2026/27** `P1` · *Zależy od: RULE-01* · *Złożoność: S*
  - **Cel:** Rozstrzygnąć, jakie dowody wystarczą dla osoby i formatu.
  - **Zakres:** Przygotuj dane wejściowe macierzy FIS-01 dla WC M/W, COC M, ICOC W, FC M i wariantów letnich. Wpisz artykuł, okno sezonów, rocznik, kod, wyjątek i stan niejasnej redakcji.
  - **DoD / akceptacja:** Każda ścieżka ma dowód źródłowy i oczekiwane dopuszczenie, odmowę lub nierozstrzygnięcie.
  - **Testy:** Granica rocznika, ostatni dzień okna, loty i wyjątek drużynowy z osobnymi wzorcami.

---

## E5: HUD i MVP (P0 — Kamień milowy MVP)

> [!NOTE]
> MVP ma zamknąć główną pętlę rozgrywki na jednej skoczni (bez sieci, licencjonowanych zawodników i rozbudowanej publiczności).

- [ ] **UI-01 — Własny renderer 2D i skalowanie** `P0` · *Zależy od: VK-05*
  - **Zakres:** Batchowanie prostokątów, atlas ikon, renderowanie tekstu SDF/MSDF (z polskimi znakami), clipping, anchor layout, skalowanie DPI (720p–4K), tryb wysokiego kontrastu i warstwa lokalizacji tekstów.
  - **DoD:** Brak wyjścia tekstów poza ekran i czytelne fonty w 720p, 1080p i 4K.
- [ ] **UI-02 — Menu podstawowe i ustawienia treningu** `P0` · *Zależy od: UI-01*
  - **Zakres:** Ekrany `MainMenu`, `HillSelect`, `TrainingSettings` (wybór skoczni, zawodnika, pory dnia, wiatru, belki), pauza, szybki restart oraz konfiguracja sterowania (klawiatura + kontroler).
  - **DoD:** Pełny przepływ `menu → skocznia → start → skok → wynik → restart` bez błędów i wycieków.
- [ ] **UI-03 — HUD przed skokiem** `P0` · *Zależy od: UI-01, RULE-04, RULE-05*
  - **Zakres:** Autorski wireframe (bez znaków nadawców): numer startowy, kraj, nazwa, miejsce, status jury, światła startowe, countdown, belka jury/trenera i referencyjna, strefy wiatru, status 95% HS.
  - **DoD:** HUD pokazuje identyczne dane jak log silnika sportowego.
- [ ] **UI-04 — HUD w trakcie lotu i po skoku** `P0` · *Zależy od: UI-03, RULE-06*
  - **Zakres:** W locie: prędkość, odległość do lidera, aktualny wiatr, stabilność/balans; po skoku: 5 not z wizualnym odrzuceniem skrajnych, punkty za odległość, belkę (+/−) i wiatr (+/−), suma, miejsce i status awansu.
  - **DoD:** Poprawne znaki `+`/`−` przy rekompensatach, pełna zgodność z `ScoreBreakdown`.
- [ ] **UI-05 — `LineToBeatService`** `P0` · *Zależy od: UI-04, RULE-02, RULE-08, HILL-08*
  - **Zakres:** Rozwiązanie nierówności sumy punktów względem aktualnego lidera przy prognozie stylu i kompensacji (z odjęciem 1. serii w finale), przeliczenie na oznaczenie profilu skoczni i obsługa skoków poza zakresem.
  - **DoD:** Linia „do prowadzenia” wyświetla się na zeskoku i jest oznaczona jako szacunek.
  - **Rozszerzenie 1.1:** Akceptacja MVP na kontrolnym celu punktowym. Tryb treningu bez lidera ukrywa cel. Adapter tabeli live dostarcza COMP-07. Ten sam widok przyjmuje oba rodzaje prognozy, aktualną belkę, wiatr, kompensaty i punkty szacunkowe.
- [ ] **UI-06 — Udźwiękowienie podstawowe (`miniaudio`)** `P0` · *Zależy od: PHYS-06, PLAT-01*
  - **Zakres:** Dźwięk najazdu, szum wiatru zależny od prędkości, dźwięk lądowania, sygnały świetlne startu.
  - **DoD:** Audio nie powoduje przycięć pętli 120 Hz ani błędów przy wielokrotnym restarcie skoku.
- [ ] **GATE-MVP — MVP Release Gate (testy zewnętrzne)** `P0` · *Zależy od: UI-02, UI-04, UI-05, UI-06*
  - **Zakres:** Przygotowanie stabilnego builda + instrukcji sterowania; zebranie min. 5 testerów (każdy po min. 10 skoków) oraz ankiety (sterowanie, odczucie odległości, czytelność wyniku, trudność); usunięcie awarii i rozbieżności punktacji.
  - **DoD:** Zamknięte wszystkie błędy krytyczne z testów przed otwarciem E6–7.

- [ ] **UI-07 — Style i widoczność celów** `P1` · *Zależy od: UI-05, HILL-08* · *Złożoność: M*
  - **Cel:** Pozwolić rozróżnić współbieżne linie w różnych kamerach.
  - **Zakres:** Osobne przełączniki, kolory, etykiety, grubość, alfa, wzory i priorytety. Zapamiętaj tryby TV, minimalny, realistyczny i wysoki kontrast.
  - **DoD / akceptacja:** Ukrycie pasa nie zmienia prognozy. Cele na tej samej odległości zachowują obie etykiety.
  - **Testy:** Restart ustawień, test zbliżenia, perspektywy zawodnika i kontrastu w obu sezonach.

---

## E6–7: Konkurs indywidualny, AI i powtórki (P0 — Vertical Slice)

- [ ] **COMP-01 — Model danych zawodów** `P0` · *Zależy od: RULE-01*
  - **Zakres:** Encje w `sim/competition/`: `Athlete`, `Nation`, `Entry`, `Event`, `RoundPlan`, `StartList`.
  - **DoD:** Testy jednostkowe konstruowania list startowych i przypisania do rund.
- [ ] **COMP-02 — Maszyna stanów konkursu** `P0` · *Zależy od: COMP-01, RULE-05*
  - **Zakres:** Stany: `Entries → Training → Qualification/Prologue → Trial → Round → Final → Provisional → Official`.
  - **DoD:** Poprawne przejścia między seriami bez utraty danych i bez zawieszeń przy przerwach.
- [ ] **COMP-03 — Selekcja, remisy i reguła awansu po upadku** `P0` · *Zależy od: COMP-02*
  - **Zakres:** Sortowanie wyników, wspólne miejsca przy remisie z pominięciem kolejnego miejsca, limity awansu (np. 50/30 dla PŚ M), remisy na granicy awansu oraz osobna reguła dopuszczenia po upadku przy `>= 95%` najdłuższej (skompensowanej) odległości (nie mylić z `95% HS`).
  - **DoD:** Przechodzą scenariusze: 60 wpisów WC M (`50 → 30`), remis na granicy bez utraty ID, upadek `95%` niezależny od progu trenera.
- [ ] **COMP-04 — Interwencje jury i publikacja wyników** `P0` · *Zależy od: COMP-03*
  - **Zakres:** Restart/powtórzenie skoku, przełożenie/anulowanie serii (wynik z ważnych pełnych rund wg reguł), `DNS`/`DSQ`/`DNF`, atomowa publikacja oficjalnego wyniku.
  - **DoD:** Test anulowanej serii zwraca wynik zgodny z regułami; ponowna publikacja nie duplikuje wyniku.
- [ ] **COMP-05 — Tabela live i log decyzji jury** `P0` · *Zależy od: COMP-04, UI-04*
  - **Zakres:** Widok tabeli wyników na żywo w trakcie konkursu oraz panel historii decyzji jury (zmiany belek, przerwy z przyczynami).
  - **DoD:** Ręczna weryfikacja spójności tabeli na 3 pełnych konkursach.
  - **Rozszerzenie 1.1:** Wystaw widok klasyfikacji przed próbą, z rewizją i etapem grupy. COMP-07 i COMP-08 subskrybują zmiany bez uprawnień do zapisu wyników.
- [ ] **AI-01 — Profile zawodników AI i skorelowana forma** `P0` · *Zależy od: COMP-01*
  - **Zakres:** Cechy 0–100 (najazd, wybicie, aerodynamika, balans, telemark, odporność na presję, stabilność, preferowany typ skoczni) oraz forma losowana z korelacją czasową (nie niezależnie co skok).
  - **DoD:** Zawodnicy o lepszych cechach i formie statystycznie wygrywają serie testowe.
  - **Zakres 1.2:** Rozdziel stan formy od szumu pojedynczego skoku. Eksportuj wersjonowane obserwacje dla selekcji.
  - **Odbiór i test 1.2:** Przy identycznej historii stan formy jest odtwarzalny. Sprawdź zmianę po urazie i brak podwójnego naliczenia treningu.
- [ ] **AI-02 — Kontroler AI na wspólnym `PhysicsCore`** `P0` · *Zależy od: AI-01, PHYS-05*
  - **Zakres:** Regulator sterujący najazdem, wybiciem, lotem i lądowaniem przez tę samą fizykę co gracz, z szumem/błędem wynikającym z cech i presji.
  - **DoD:** Realistyczny rozkład odległości i not botów na skoczni kalibracyjnej.
- [ ] **AI-03 — Symulacja batchowa headless i opcjonalny tryb szybki** `P0` · *Zależy od: AI-02, COMP-04*
  - **Zakres:** Uruchamianie konkursów bez GPU z deterministycznym seedem per skok; opcjonalny skalibrowany model statystyczny przechodzący przez ten sam `ScoringEngine`.
  - **DoD:** 100 konkursów headless bez duplikatów i nienaturalnych wyników; spełniony benchmark szybkości (np. 100 skoków `< 5 s`).
- [ ] **REPLAY-01 — Rejestr próbek powtórek** `P0` · *Zależy od: PHYS-01*
  - **Zakres:** Zapis próbek pozycji/trajektorii, stanu animacji, czasu i zdarzeń skoku (bez zakładania identyczności float między różnymi CPU).
  - **DoD:** Rozmiar bufora replay zoptymalizowany pod cały konkurs lub ostatnie skoki.
  - **Rozszerzenie 1.1:** Oprócz próbek widoku zdefiniuj wersjonowany kanał wejść, seedów, zdarzeń jury i pogody dla prób rankingowych. Przydatność do odtworzenia weryfikuje P2-05.
- [ ] **REPLAY-02 — Odtwarzacz replay w grze** `P0` · *Zależy od: REPLAY-01, UI-02*
  - **Zakres:** Odtwarzanie skoku po zakończeniu próby: pauza, przewijanie osi czasu, przełączanie kamer (TV, z belki, boczna, śledząca).
  - **DoD:** Odtworzenie dowolnego skoku z konkursu Vertical Slice z płynną interpolacją.

- [ ] **COMP-06 — Macierz progów i wyjątków** `P0` · *Zależy od: RULE-01, COMP-03* · *Złożoność: S*
  - **Cel:** Ustalić kiedy konkurencja daje podstawę do prognozy awansu.
  - **Zakres:** Dla fazy, cyklu i płci powiąż limit, remis, wyjątek i podstawę przepisu z wersją Ruleset. Oznacz luki do audytu FIS-01.
  - **DoD / akceptacja:** Aktywna konfiguracja wyznacza limit. Niezweryfikowana komórka zwraca niedostępność.
  - **Testy:** Przykłady z protokołów kwalifikacji i drugiej serii plus zmieniony limit custom.
- [ ] **COMP-07 — LeaderThresholdService i lider live** `P0` · *Zależy od: COMP-05, RULE-08, UI-05* · *Złożoność: M*
  - **Cel:** Podłączyć UI-05 do bieżącego lidera rywalizacji.
  - **Zakres:** Publikuj niemutowalny snapshot z rewizją, serią, stanem przed skokiem i sumą lidera. CompetitionTargetService wywołuje wspólny solver.
  - **DoD / akceptacja:** Zmiana lidera lub anulowanie skoku odświeża TO BEAT. Bez lidera brak celu.
  - **Testy:** Pierwsza i druga seria, remis, poprzednie punkty, cofnięcie decyzji jury.
- [ ] **COMP-08 — QualificationThresholdService** `P0` · *Zależy od: COMP-06, COMP-07* · *Złożoność: M*
  - **Cel:** Pokazać minimalną odległość dla bieżącego progu awansu.
  - **Zakres:** Ustal ostatnie premiowane miejsce, wyjątki i gwarancję z polityki formatu. Przekaż warunek solverowi oraz czarny deskryptor i stan HUD.
  - **DoD / akceptacja:** Próg prowizoryczny jest podpisany. Przy pustym progu brak pasa, przy pewnym awansie pojawia się komunikat.
  - **Testy:** Zmiana progu w trakcie skoku, niepełna lista, remis na granicy i awans wyjątkowy.
- [ ] **REPLAY-03 — Migawki celów na osi czasu** `P0` · *Zależy od: REPLAY-01, REPLAY-02, COMP-08* · *Złożoność: M*
  - **Cel:** Odtwarzać historyczny obraz rywalizacji.
  - **Zakres:** Zapisuj co zmianę takt, prognozę, stan klasyfikacji, pomiar wiatru, belki i wartości linii. Wersjonuj kanał i opcję ukrycia.
  - **DoD / akceptacja:** Seek i zmiana kamery przywracają ten sam próg. Stara powtórka bez kanału ukrywa cele.
  - **Testy:** Replay po zmianie lidera, wiatru i rulesetu oraz odczyt starszego pliku.

- [ ] **AI-04 — Ocena wyników, formy i regularności** `P1` · *Zależy od: AI-01, COMP-04* · *Złożoność: M*
  - **Cel:** Porównać kandydata z różnych cykli i podać pewność oceny.
  - **Zakres:** Znormalizuj miejsca, punkty, siłę stawki i odchylenie od oczekiwań. Z formy AI-01, treningów, umiejętności i zdrowia zbuduj wektor cech ze znacznikiem czasu.
  - **DoD / akceptacja:** Skala jest wspólna, a brak obserwacji i pojedyncza porażka mają kontrolowany wpływ.
  - **Testy:** Próby syntetyczne o tej samej liczbie punktów i różnej sile stawki, debiut bez historii, DNS i brak kwalifikacji.
  - [ ] **AI-04.1 — Normalizacja między cyklami.** Dla dwóch ręcznie opisanych stawek o różnej sile ta sama liczba punktów daje różne oceny oczekiwanego poziomu wyższego cyklu.
  - [ ] **AI-04.2 — Ocena bieżącej formy.** Sprawdź rosnący i malejący trend na ustalonych oknach wyników. Usunięcie przyszłej obserwacji zachowuje ocenę z dnia przeglądu.
  - [ ] **AI-04.3 — Regularność i pewność.** Przy tej samej średniej oceniaj stabilniejszą serię korzystniej. Przy jednym starcie zwróć niską pewność i ogranicz wpływ odstającej obserwacji.
- [ ] **AI-05 — Profile trenera i stabilność rotacji** `P1` · *Zależy od: AI-04* · *Złożoność: M*
  - **Cel:** Generować powtarzalny ranking rekomendacji dla kraju.
  - **Zakres:** Konfiguracja pięciu polityk, wag, minimalnej próby, dwóch progów zmiany, ochrony debiutanta i odstępu przeglądów. Wynik obejmuje powód i ważność rekomendacji.
  - **DoD / akceptacja:** Profil zmienia preferencje bez zmiany praw FIS. Identyczna migawka oraz seed dają ten sam ranking mimo permutacji wejścia.
  - **Testy:** Porównanie pięciu profili na jednej stawce, remis, pojedynczy słaby skok i trwały spadek formy.
  - [ ] **AI-05.1 — Polityki trenerów.** Na tym samym składzie i ziarnie porównaj uszeregowanie młodego i doświadczonego kandydata dla pięciu profili z przygotowaną tabelą.
  - [ ] **AI-05.2 — Ochrona przed nadmierną rotacją.** Skonfiguruj oddzielne progi, minimalną próbę i odstęp. W K08 pojedyncze potknięcie pozostawia chronionego zawodnika w kadrze.

---

## E8: Duety, drużyny, KO i High Five (P1)

- [ ] **FMT-01 — Architektura strategii formatów** `P1` · *Zależy od: COMP-04*
  - **Zakres:** Interfejs strategii budujący `RoundPlan` i reguły selekcji (`IndividualFormat`, `KOFormat`, `HighFiveFormat`, `TeamFormat`, `SuperTeamFormat`, `MixedTeamFormat`) bez duplikacji silnika konkursu.
  - **DoD:** Dodanie nowego formatu nie wymaga modyfikacji głównej maszyny stanów konkursu.
- [ ] **FMT-02 — Format Super Team (duety)** `P1` · *Zależy od: FMT-01*
  - **Zakres:** 2 zawodników × 3 rundy (`wszystkie ekipy → 12 → 8`), 2 grupy w rundzie, odwrócona kolejność i przerwy wg regulaminu.
  - **DoD:** Test 15 duetów bez remisów daje `15 → 12 → 8` i po 6 skoków dla finalistów.
- [ ] **FMT-03 — Formaty drużynowe i mieszane** `P1` · *Zależy od: FMT-01*
  - **Zakres:** `Team` (4 × 2 rundy, finał 8 ekip, aktualizacja list startowych po grupach), `Mixed Team` (2W+2M, podział/kolejność grup), `Mixed Super Team` (1W+1M), obsługa `TeamEntry`, braków członka drużyny oraz `DSQ/DNS/DNF` pojedynczej grupy.
  - **DoD:** Test 10 drużyn daje `10 → 8` i po 8 skoków dla finalistów; poprawna obsługa DSQ w mikście.
- [ ] **FMT-04 — Formaty KO i High Five** `P1` · *Zależy od: FMT-01*
  - **Zakres:** KO (M: 25 par + 5 LL; W: 15 par + 5 LL), High Five (M: 10 grup po 5 → 20 + 5; W: 8 grup po 5 → 16 + 4), `snake seeding`, reguły remisów i braków uczestników; nie zakładać identycznych reguł M i W.
  - **DoD:** Testy 50 skoczków KO M i High Five M przechodzą bez wyjątków w przypadkach brzegowych.
- [ ] **FMT-05 — Loty narciarskie i mistrzostwa** `P1` · *Zależy od: FMT-01*
  - **Zakres:** Odrębne zasady kwalifikacji i limitów (loty: 40 w konkursie), reguły wieku, liczby serii i klasyfikacje medalowe dla MŚ 2027, MŚJ i MŚ w lotach (IO jako ruleset poza sezonem 2026/27).
  - **DoD:** Aktywacja mistrzostw używa wyłącznie właściwego rulesetu medalowego.
- [ ] **FMT-06 — HUD dla formatów grupowych i turniejów** `P1` · *Zależy od: FMT-02, FMT-03, FMT-04, UI-04*
  - **Zakres:** Widok składów, grup, par KO, tabeli lucky losers, sumy drużyny, strefy awansu oraz klasyfikacji turniejów wielokonkursowych (suma not, np. TCS).
  - **DoD:** Czytelna prezentacja kolejności grup i stanu awansu dla każdego formatu.
  - **Rozszerzenie 1.1:** Widok formatu wykorzystuje politykę progu FMT-07/08 po jej dostarczeniu. Tryb bez porównywalnej grupy pokazuje stan niedostępny.

- [ ] **FMT-07 — Cele drużyn, mikstów i duetów** `P1` · *Zależy od: FMT-02, FMT-03, COMP-08* · *Złożoność: M*
  - **Cel:** Porównywać sumy zespołów na równoważnym etapie.
  - **Zakres:** Polityka grupy i rundy wybiera komplet porównywalnych skoków oraz liczbę awansujących. Przekazuje sumę drużyny do obu usług.
  - **DoD / akceptacja:** Drużyna z dodatkowym ukończonym skokiem nie staje się automatycznie celem dla wcześniejszej grupy.
  - **Testy:** Zamieniona kolejność, Super Team, mikst, remis i odwołana grupa.
- [ ] **FMT-08 — Cele KO i lucky losers** `P1` · *Zależy od: FMT-04, COMP-08* · *Złożoność: M*
  - **Cel:** Rozróżnić wynik pary i klasyfikację przegranych.
  - **Zakres:** Strategia wskazuje źródło progu pary, dostępne miejsca i wyjątki. High Five i dalsze formaty deklarują obsługiwane fazy.
  - **DoD / akceptacja:** Zmiana wyniku innej pary aktualizuje właściwy próg. Nieobsługiwany wariant zgłasza brak celu.
  - **Testy:** Przegrana w parze z awansem, ostatni lucky loser i para bez wyniku.

---

## E9: Puchary, rankingi i limity (P1)

- [ ] **RANK-01 — `RankingLedger` i tabele punktowe** `P1` · *Zależy od: COMP-04*
  - **Zakres:** Księga transakcji punktowych z unikatowym kluczem `(eventId, rankingId, entryId)`; konfiguracja tablicy 30 miejsc (100..1), Team (400..50) i Super Team (200..10).
  - **DoD:** Remis 1. miejsca daje po 100 pkt i kolejne miejsce 3. (60 pkt); ponowna publikacja eventu nie dodaje punktów.
- [ ] **RANK-02 — Klasyfikacje PŚ, Puchar Narodów i Turnieje** `P1` · *Zależy od: RANK-01, FMT-06*
  - **Zakres:** PŚ generalny M/W, loty, U23 (weryfikacja rocznika), Puchar Narodów (indywidualne + drużynowe), klasyfikacje turniejowe (z sumy not, nie punktów PŚ) oraz tie-break sezonu właściwy dla cyklu.
  - **DoD:** Zgodność obliczeń z oficjalnymi zasadami punktacji PŚ i turniejów.
- [ ] **RANK-03 — Niższe cykle i SGP** `P1` · *Zależy od: RANK-01, COMP-08*
  - **Zakres:** COC M, ICOC W, FIS Cup M, SGP M/W z rozdzieleniem rankingów letnich i zimowych oraz obsługą grup narodowych tam, gdzie obowiązują.
  - **DoD:** Niezależne tabele i limity dla każdego cyklu i sezonu.
  - **Zakres 1.2:** Konfiguracja CupHierarchy wiąże szczebel, płeć, sezon, nawierzchnię i listę opcjonalnych imprez juniorskich/krajowych.
  - **Odbiór i test 1.2:** GP jest letnim odpowiednikiem najwyższego poziomu. Test przejścia lato/zima przy wielu uprawnieniach zawodnika.
  - **Rozszerzenie 1.1:** Uruchom polityki COMP-06/08 dla COC, ICOC, FIS Cup i SGP na przypiętych wydaniach. Brak zweryfikowanej komórki pozostawia cel niedostępny.
- [ ] **RANK-04 — Rankingi kroczące (`WRL/CRL/ICRL`) i `QuotaService`** `P1` · *Zależy od: RANK-03*
  - **Zakres:** Kroczące okresy rankingowe (niezerowane na początku zimy), budowanie snapshotu limitów na granicy okresu, limity gospodarzy, rozliczenie bonusów NSA po zakończeniu periodu.
  - **DoD:** Wynik pojedynczego konkursu nie zmienia limitów w środku okresu; testy na granicy okresów przechodzą.
  - **Zakres 1.2:** Dla właściwego cyklu zasil QuotaService z WRL/CRL/ICRL i wyników periodu. Wersjonuj beneficjenta, przedział ważności i ograniczenia każdego miejsca, limity gospodarza, maksimum i właściwy wariant eventu.
  - **Odbiór i test 1.2:** Porównaj startową kolumnę oficjalnych list P3 z niezależnymi danymi wzorcowymi. Test zamknięcia periodu, remisu na granicy, bonusu juniora i zmniejszenia puli.
  - [ ] **RANK-04.1 — Ranking periodu.** Po zamknięciu P2 porównaj ranking ręcznie policzony z wyników ze stanem CRL i punktacją FIS Cup. Reimport tych samych wyników zachowuje wartości.
  - [ ] **RANK-04.2 — Przydział miejsc na następny period.** Po odbiorze RANK-04.1 porównaj kraj, typ miejsca i ważność przydziału z listą FIS P3. Ponowne przeliczenie po jednym konkursie P3 zachowuje przydział.
- [ ] **RANK-05 — Importer kalendarzy 2026/27** `P1` · *Zależy od: RANK-02, RANK-03*
  - **Zakres:** Import CSV/JSON osobnych kalendarzy WC M/W, SGP, COC/ICOC/FIS Cup z metadanymi (`hillId`, kategoria, płeć, `formatId`, `periodId`, turniej, nawierzchnia, status, wersja zasad); obsługa konfliktów dat, przesunięć, anulowań i zawodów równoległych.
  - **DoD:** Zmiana pliku kalendarza nie nadpisuje rozpoczętej kariery; raport pokrycia skoczni.
- [ ] **RANK-06 — Rekordy, statystyki i macierz kompletności** `P1` · *Zależy od: RANK-05*
  - **Zakres:** Rekordy skoczni, PB/SB, zwycięstwa, podia, medale, filtry historii (rok, cykl, płeć, kraj, obiekt) oraz wygenerowanie macierzy coverage (`seria × płeć × format × ranking × limit × źródło` ze statusami `VERIFIED/TODO/NOT APPLICABLE`).
  - **DoD:** Pełna macierz bez nieoznakowanych komórek.
  - **Rozszerzenie 1.1:** Zdefiniuj wspólne filtry historii i statystyk. RANK-07 odpowiada za uznanie skoku, CAR-07 za trwałość, CAR-09 za prezentację. Kalendarz RANK-05 nie jest zależnością repozytorium lokalnego.

- [ ] **RANK-07 — Kategorie i kwalifikowalność rekordu** `P1` · *Zależy od: RULE-06, PHYS-05* · *Złożoność: M*
  - **Cel:** Jednoznacznie kwalifikować skok do LR, PB, kariery lub próby rankingowej.
  - **Zakres:** HillRecordService ocenia wynik, upadek, tryb, pogodę, wersje fizyki/geometrii, mody i pomoce. Kategorie oddzielają trening od rywalizacji.
  - **DoD / akceptacja:** Dwóch lokalnych graczy współdzieli LR, zachowując własne PB. Zwracany jest powód odmowy.
  - **Testy:** Granica fall line, upadek, custom wind, niezgodne wersje, remis i dyskwalifikacja.
- [ ] **RANK-08 — Kontrakt GlobalRecordProvider** `P1` · *Zależy od: RANK-07* · *Złożoność: S*
  - **Cel:** Odblokować UI i pracę offline przed backendem.
  - **Zakres:** Typowany wynik: potwierdzony, brak, cache z czasem, niedostępny, testowy. Test double wyłącznie w testach lub oznaczonym trybie deweloperskim.
  - **DoD / akceptacja:** Pusta odpowiedź i brak sieci nigdy nie produkują fikcyjnego WR.
  - **Testy:** Test kontraktu z pustą odpowiedzią, niezgodną kategorią i timeoutem.

- [ ] **RANK-09 — AthleteEligibilityService** `P1` · *Zależy od: RULE-09, RANK-01, RANK-03* · *Złożoność: M*
  - **Cel:** Ocenić osobiste prawo startu w każdym cyklu niezależnie od przydzielonego miejsca.
  - **Zakres:** Odczytaj kod, rocznik, punkty/miejsca, daty i regułę formatu. Zachowaj źródła oraz wiele równoczesnych uprawnień. Sporne komórki eskaluj do FIS-02.
  - **DoD / akceptacja:** Przyznanie prawa nie tworzy entry. Pominięcie w składzie nie usuwa ważnego prawa.
  - **Testy:** FC→COC, COC→WC, ICOC→WC z rozróżnieniem potwierdzonej podstawy i trybu custom, błędny kod i wygasłe okno.
- [ ] **RANK-10 — Okna zgłoszeń i kolizje terminów** `P1` · *Zależy od: RANK-05* · *Złożoność: M*
  - **Cel:** Współdzielić dostępność zawodnika między wszystkimi reprezentacjami i cyklami.
  - **Zakres:** Rozszerz importer o termin zgłoszeń, oficjalne treningi, strefę czasu i rewizję wydarzenia. Zmiana daty lub anulowanie zwalnia albo unieważnia przyszłą rezerwację.
  - **DoD / akceptacja:** Nie da się przyjąć dwóch zachodzących przedziałów tej samej osoby. Rozpoczęty event zachowuje listę.
  - **Testy:** Weekend WC/COC, przełożenie po akceptacji, odwołanie i dwie rezerwacje na tę samą chwilę.

---

## E10: Kariera i trwały zapis (P1)

- [ ] **CAR-01 — Schemat SQLite i system migracji** `P1` · *Zależy od: RANK-01, COMP-01*
  - **Zakres:** Tabele z kluczami obcymi: `athlete`, `nation`, `hill`, `event`, `entry`, `round`, `jump`, `score`, `jury_decision`, `result`, `ranking_ledger`, `quota_snapshot`, `save_meta`; wersjonowane migracje schematu.
  - **DoD:** Testy migracji ze starszej wersji bazy oraz integralności kluczy obcych.
- [ ] **CAR-02 — `CareerController` i system kontroli/sankcji** `P1` · *Zależy od: CAR-01, RANK-04, AI-03*
  - **Zakres:** Przebieg kalendarza, symulacja dni, rozwój umiejętności i skorelowana forma, planowanie przeglądów kadr w kalendarzu i publikacja zdarzeń dla CAR-12/13; obsługa statusów kontroli sprzętu (narty, kombinezon, masa/BMI, DSQ, sankcje z osobnych tabel sezonowych bez przypisywania fikcyjnych naruszeń prawdziwym osobom).
  - **DoD:** Pełny sezon 2026/27 przechodzi headless od początku do końca z przeniesieniem historii.
- [ ] **CAR-03 — Tryb trenera reprezentacji** `P1` · *Zależy od: CAR-02, FMT-03, CAR-13, CAR-16*
  - **Zakres:** Nominacje kadry w granicach limitów, przypisywanie do cykli i grup, składy duetów/drużyn, zarządzanie treningiem, preferencje startowe oraz decyzja o obniżeniu belki podczas zawodów.
  - **DoD:** Gracz może poprowadzić reprezentację przez pełny weekend drużynowy i indywidualny.
  - **Zakres 1.2:** Składy ręczne, asystent i zatwierdzanie dla wszystkich kadr, odpoczynek, drużyny, miksty i duety.
  - **Odbiór i test 1.2:** Gracz może poprawić nieprawidłową propozycję przed terminem. Sprawdź odmowę rezerwacji osoby już zgłoszonej oraz uzasadnienie w panelu.
- [ ] **CAR-04 — Tryb skoczka oraz tryb obserwatora** `P1` · *Zależy od: CAR-02, CAR-14, CAR-15, CAR-16*
  - **Zakres:** *Kariera skoczka:* sterowanie własnymi skokami, symulacja reszty stawki, wyważony rozwój bez „magicznego” skoku parametrów, awans z FC/COC do PŚ. *Obserwator/organizator:* symulacja konkursu, ręczne zmiany belki jako jury, kamery, przerwy i statystyki.
  - **DoD:** Oba tryby grywalne przez cały sezon bez blokad UI.
  - **Zakres 1.2:** Pokaż rolę, dopuszczenie, konkurentów, oczekiwania, przyczynę decyzji i kolejny przegląd.
  - **Odbiór i test 1.2:** Kariera skoczka wymaga przyjętej nominacji, odstępstwo Sandbox jest oznaczone. Test: prawo bez miejsca, rezerwa, czasowa degradacja i powrót.
- [ ] **CAR-05 — Zapis transakcyjny, autosave i odporność na mody** `P1` · *Zależy od: CAR-01*
  - **Zakres:** Transakcje atomowe, autosave przed/po konkursie i po każdej rundzie, backup poprzedniego zapisu, zapisywanie wersji reguł, profili, seeda i stanu RNG/kolejki.
  - **DoD:** Zapis w połowie konkursu i ponowne wczytanie daje identyczny przebieg w tym buildzie; awaria w trakcie zapisu nie psuje poprzedniego save’a; edycja modów nie mutuje trwającej kariery.
- [ ] **CAR-06 — UI kariery i podsumowanie sezonu** `P1` · *Zależy od: CAR-03, CAR-04, RANK-06, CAR-17*
  - **Zakres:** Dashboard kariery, kalendarz, zakładki klasyfikacji i statystyk, karta skoczka, ekran podsumowania sezonu i przejście do nowego sezonu z zachowaniem historii.
  - **DoD:** Ręczne rozegranie krótkiego sezonu od otwarcia po podsumowanie końcowe.
  - **Zakres 1.2:** Panel reprezentacji łączy rekomendacje, role wszystkich kadr, kalendarz, wolne miejsca, ustawienia i wiadomości.
  - **Odbiór i test 1.2:** Powody odmowy są zgodne z odpowiedzią walidatora. Test UI: ręczne zatwierdzenie, brak miejsca, wyciszenie powiadomień i zmiana save.

- [ ] **CAR-07 — LocalRecordRepository i historia SQLite** `P1` · *Zależy od: CAR-01, RANK-07* · *Złożoność: M*
  - **Cel:** Zachować rekordy po restarcie.
  - **Zakres:** Migracja indeksów kategorii i historii. W transakcji po oficjalnym zakończeniu skoku aktualizuj LR i PersonalBestService, deduplikuj jumpId.
  - **DoD / akceptacja:** Restart zachowuje rekord i poprzedników. Powtórne przetworzenie skoku nie powiela powiadomienia.
  - **Testy:** Stary zapis, dwóch graczy, awaria przed zatwierdzeniem i ponowienie.
- [ ] **CAR-08 — Rekordy w zapisie kariery** `P1` · *Zależy od: CAR-07, CAR-02* · *Złożoność: S*
  - **Cel:** Obsłużyć zawodników AI i gracza w izolacji saveId.
  - **Zakres:** Osobny zakres rekordu kariery oraz eksport i odczyt z autosave. Oddziel dane realnej skoczni wraz z datą i źródłem.
  - **DoD / akceptacja:** Wczytanie innej kariery nie modyfikuje bieżącego LR ani PB.
  - **Testy:** Dwa zapisy, jeden skok AI i import nowej wersji geometrii.
- [ ] **CAR-09 — Rekordy w menu, HUD i na śniegu** `P1` · *Zależy od: CAR-07, RANK-08, HILL-08, UI-07, RANK-06* · *Złożoność: M*
  - **Cel:** Pokazać historię obiektu i informację o pobiciu rekordu.
  - **Zakres:** Filtry skoczni, osoby i kategorii, linie LR/WR, opcjonalne PB i realny rekord. Reaguj na commit transakcji lub synchronizację.
  - **DoD / akceptacja:** Menu, statystyki, HUD i pas mają zgodną rewizję. Brak globalnego dostawcy nie blokuje LR.
  - **Testy:** Pobicie LR po poprawnym skoku, wyłączony PB, pusty cache i zbieg LR/WR.
- [ ] **CAR-10 — Historyczne rekordy w replay** `P1` · *Zależy od: CAR-09, REPLAY-03, CAR-08* · *Złożoność: S*
  - **Cel:** Zachować rekordy obowiązujące przed próbą.
  - **Zakres:** Dołącz do kanału migawkę ID, kategorii, wartości i statusu LR/PB/WR/kariery. Odtwarzacz nie odpytuje bieżącego rankingu.
  - **DoD / akceptacja:** Nowszy rekord lub gra offline nie przesuwają linii w starym replayu.
  - **Testy:** Odtwórz po pobiciu LR, zmianie WR i odłączeniu sieci.

- [ ] **CAR-11 — Dane kadry i migracja zapisów** `P1` · *Zależy od: CAR-01, RANK-09, RANK-04* · *Złożoność: M*
  - **Cel:** Zachować role, oceny i decyzje dla wielu cykli w każdym save.
  - **Zakres:** Rozszerz migracje CAR-01 o uprawnienia, rekomendacje, rezerwacje, historię decyzji i wersje polityki. Powiąż wyniki i quota po istniejących ID.
  - **DoD / akceptacja:** Starszy save zachowuje skład, historię i punkty. Brakującym faktom nadaje stan nieznany. Migracja jest atomowa.
  - **Testy:** Upgrade starej bazy, przerwanie migracji, ponowienie i kontrola stanu rankingów i rekordów.
  - [ ] **CAR-11.1 — Schemat i historia zmian.** Na czystej bazie zapisz dwa równoczesne uprawnienia oraz sekwencję powołanie–powrót. Odczyt według daty wskazuje właściwy skład.
  - [ ] **CAR-11.2 — Migracja starego zapisu.** Po CAR-11.1 porównaj liczność wyników, punkty i rekordy przed migracją i po niej. Wstrzymaj migrację w połowie i potwierdź odtworzenie stanu.
- [ ] **CAR-12 — Walidacja i blokada zgłoszenia** `P1` · *Zależy od: CAR-11, RANK-10, CAR-02, FMT-02, FMT-03* · *Złożoność: M*
  - **Cel:** Zapewnić legalny skład dla AI i gracza we wszystkich trybach regulaminowych.
  - **Zakres:** CompetitionEntryValidator sprawdza osobę, quota i rodzaj miejsca, uraz, sankcję, emeryturę, deadline, kolizję, grupę i skład mikstu/duetu. Zamroź listę po starcie.
  - **DoD / akceptacja:** Odmowa ma kod i powód. Utrata prawa, choroba i mniejsza quota wymuszają ponowną walidację przyszłych wpisów.
  - **Testy:** Brak prawa mimo miejsca, limit gospodarza, miejsce juniorskie, DNS między seriami i brak legalnego rezerwowego.
  - [ ] **CAR-12.1 — Dyspozycyjność i zastępstwa.** Wprowadź uraz, sankcję i zakończenie kariery przed i po zamknięciu listy. Odbierz tylko prawnie dozwolone zastępstwa oraz właściwy powód odmowy.
  - [ ] **CAR-12.2 — Zmiana przydziału i terminu.** Zmniejsz przyszły limit o jedno miejsce i odwołaj drugi event. Porównaj wakaty, rezerwacje i zamrożone listy z ręcznym wzorcem.
  - [ ] **CAR-12.3 — Skład dla formatu.** Dla drużyny, mikstu i Super Team sprawdź rozmiar, płeć, uprawnienia każdej grupy i brak powtórzonej osoby. Test obejmuje legalny wyjątek drużynowy.
- [ ] **CAR-13 — NationalTeamManager i rezerwy** `P1` · *Zależy od: CAR-12, AI-05, CAR-05* · *Złożoność: M*
  - **Cel:** Złożyć przyszłe składy dla każdej aktywnej federacji.
  - **Zakres:** Najpierw filtruj dostępnych, potem porównuj kandydatów tej samej reprezentacji. Zapisuj propozycję, rezerwowych, ręczną akceptację i zatwierdzenie w transakcji. Planuj odpoczynek i imprezy docelowe.
  - **DoD / akceptacja:** Zmiana grupy lub odrzucenie przez gracza nie narusza limitu. Ponowienie nie dubluje wpisu.
  - **Testy:** Dwie nominacje jednocześnie, kontuzja przed i po terminie, rezerwa w Super Team i awaria przed commit.
  - [ ] **CAR-13.1 — Lista podstawowa i rezerwa.** Na weekend z sześcioma kandydatami i czterema miejscami porównaj imienną propozycję i kolejność rezerw z przygotowaną konfiguracją.
  - [ ] **CAR-13.2 — Decyzja trenera AI.** Po CAR-13.1 zasymuluj równoległe zawody wszystkich federacji. Dla każdego kraju porównaj zatwierdzoną nominację albo uzasadniony wakat z oczekiwaniem.
- [ ] **CAR-14 — Powołanie w górę i debiut** `P1` · *Zależy od: CAR-13* · *Złożoność: M*
  - **Cel:** Zaoferować start dobrze dysponowanemu kandydatowi na wolne miejsce.
  - **Zakres:** Porównaj rezerwę z obecnym składem po spełnieniu warunków cyklu. Włącz ochronę debiutanta, powody odmowy i ścieżkę juniorską dla skonfigurowanych imprez.
  - **DoD / akceptacja:** Ta sama dobra forma daje nominację przy legalnym wolnym miejscu albo uzasadnione oczekiwanie przy pełnym składzie.
  - **Testy:** FC→COC, COC→WC, ICOC→WC oraz junior bez prawa startu.
- [ ] **CAR-15 — Przesunięcie w dół, odpoczynek i powrót** `P1` · *Zależy od: CAR-13, CAR-14* · *Złożoność: M*
  - **Cel:** Umożliwić odbudowę formy bez utraty dorobku.
  - **Zakres:** Obsłuż wielotygodniowy spadek, rezerwowego w lepszej formie, zmniejszenie quota, zmęczenie i powrót po kontuzji. Wyznacz kolejny przegląd i drogę powrotu.
  - **DoD / akceptacja:** Spadek WC→COC, COC→FC lub WC→ICOC zmienia preferencję i przyszłe zgłoszenia. Lepsza dyspozycja umożliwia powrót.
  - **Testy:** Sekwencja słaba–dobra, odpoczynek zamiast degradacji i zgodność historii przed/po zmianie.
- [ ] **CAR-16 — Ustawienia powołań per zapis** `P1` · *Zależy od: CAR-13, CAR-11* · *Złożoność: S*
  - **Cel:** Sterować automatyzacją również w trakcie kariery.
  - **Zakres:** Oddziel globalne ruchy między cyklami, powołania skoczka gracza i zawodników AI, delegowanie składu reprezentacji gracza asystentowi, rytm weekend/period/sezon, intensywność, młodzież, próbę, zgodę ręczną i powiadomienia. CareerController obsługuje rewizję przy następnej otwartej decyzji.
  - **DoD / akceptacja:** OFF zachowuje preferencje i umożliwia ręczne nominacje. Walidacja działa przy OFF. ON nie resetuje stanu.
  - **Testy:** Macierz przełączników, zmiana między seriami, restart dwóch zapisów i ponowne włączenie.
  - [ ] **CAR-16.1 — Konfiguracja kariery.** Dwa zapisy z różnymi częstotliwościami i zgodą ręczną zachowują własne ustawienia po restarcie.
  - [ ] **CAR-16.2 — Wyłączenie i wznowienie.** Po CAR-16.1 przejdź przez K12–K14 dla trenera i skoczka. Odmowa nielegalnego zgłoszenia jest identyczna przy obu stanach przełącznika.
- [ ] **CAR-17 — CareerNewsService i dziennik decyzji** `P1` · *Zależy od: CAR-13, CAR-16* · *Złożoność: S*
  - **Cel:** Wyjaśnić kto, kiedy i dlaczego zmienił skład.
  - **Zakres:** Emituj komunikaty o prawie startu, zmianie limitu, nominacji, debiucie, zmianie cyklu, powrocie i ogłoszeniu weekendu. Deduplikuj po decyzji i odbiorcy.
  - **DoD / akceptacja:** Komunikat kadrowy zawiera datę, osobę, kraj, cykle i przyczynę. Historia pozostaje po wyciszeniu powiadomień.
  - **Testy:** Wczytanie save po commit, podwójne zdarzenie oraz zmiana samej quota bez powołania.

---

## E11: Edytor, skocznie i oprawa (P1)

- [ ] **CONTENT-01 — `Hill Editor` (narzędzie `tools/`)** `P1` · *Zależy od: HILL-06, UI-01*
  - **Zakres:** Panel 2D z przeciąganiem węzłów i stycznych, podgląd 3D, umieszczanie belek, stref wiatru i znaczników, import CSV/JSON, walidator geometrii/źródeł, eksport do pakietu skoczni.
  - **DoD:** Możliwość utworzenia, zwalidowania i wyeksportowania nowej skoczni bez ręcznej edycji JSON.
- [ ] **CONTENT-02 — Baza homologacji i mapowanie kalendarza** `P1` · *Zależy od: RANK-05, CONTENT-01*
  - **Zakres:** Zebranie homologacji FIS i profili w kolejności: Zakopane, Wisła/Lillehammer/Ruka, Turniej Czterech Skoczni (Oberstdorf, Garmisch, Innsbruck, Bischofshofen), mamuty (Planica, Vikersund, Kulm), skocznie normalne/mniejsze (COC/ICOC/FIS Cup). Przypisanie `hillId` do każdego eventu w kalendarzu.
  - **DoD:** Każda skocznia ma dokument źródłowy, licencję, min. 20 skoków testowych, poprawne kamery, brak penetracji, jawne oznaczenie ewentualnego profilu przybliżonego. Zero eventów kalendarza bez profilu.
- [ ] **CONTENT-03 — Low-poly art kit i animacje** `P1` · *Zależy od: PHYS-06, HILL-05*
  - **Zakres:** Modułowy model skoczka (glTF 2.0), animacje najazdu, wybicia, lotu, telemarku, lądowania i upadku; warianty nart, kasków i kombinezonów; proste bandy, instancjonowane drzewa i niewielka publiczność (fikcyjne marki/wizerunki bez licencji).
  - **DoD:** Czytelna sylwetka skoczka w locie na tle zeskoku i nieba.
- [ ] **CONTENT-04 — Warianty sezonowe/oświetlenia i mod packi** `P1` · *Zależy od: CONTENT-03, VK-05*
  - **Zakres:** Wariant zimowy (śnieg), letni (igelit), nocny (jeden kierunkowy reflektor + oświetlenie, opcjonalny shadow pass, mgła, opady), kamery TV oraz pakiet modów z manifestem, wersją i walidatorem.
  - **DoD:** Poprawne przełączanie wariantów pogody i pory dnia wg konfiguracji eventu.
- [ ] **CONTENT-05 — Optymalizacja renderera** `P1` · *Zależy od: CONTENT-03, CONTENT-04, VK-07*
  - **Zakres:** Instancing drzew i publiczności, frustum culling, prosty LOD, ograniczenie draw calls, usunięcie zbędnych efektów.
  - **DoD:** Spełniony cel 60 FPS @ 1080p na docelowej konfiguracji testowej.
  - **Rozszerzenie 1.1:** Zmierz batching, distance culling, atlasy, zasoby VMA, cache geometrii oraz koszt cieni. Ładowanie asynchroniczne włączaj po pomiarze i teście bezpiecznego przekazania buforów.

- [ ] **CONTENT-06 — Edytor stref i infrastruktury** `P1` · *Zależy od: CONTENT-01, HILL-10* · *Złożoność: M*
  - **Cel:** Umożliwić autorowi poprawianie rozpoznawalnych cech obiektu.
  - **Zakres:** W Hill Editor dodaj obrysy stref, parametry rozmieszczenia, ręczne landmarki, podgląd kamer i kolizji stref wykluczenia.
  - **DoD / akceptacja:** Eksport i ponowny import profilu zachowują rozmieszczenie i ręczne wyjątki.
  - **Testy:** Round trip, usunięty prefab, strefa na zeskoku i zasłonięta kamera.
- [ ] **CONTENT-07 — DEM i lokalny układ skoczni** `P1` · *Zależy od: CONTENT-06, HILL-06* · *Złożoność: M*
  - **Cel:** Osadzić stadion w udokumentowanym krajobrazie.
  - **Zakres:** Importer offline DEM i wektorów przelicza CRS, metry, wysokości, obrót osi najazdu i próg. Manifest źródeł, licencji, dat i błędów pomiaru.
  - **DoD / akceptacja:** Kontrolne punkty pokrywają się z pomiarem w uzgodnionej tolerancji. Braki opisane jako przybliżenie.
  - **Testy:** Trzy punkty kontrolne, błędna oś/pion, brak rastra i test prawa do dystrybucji.
- [ ] **CONTENT-08 — Publiczność i reakcje** `P1` · *Zależy od: CONTENT-03, CONTENT-06, VK-07, CAR-09* · *Złożoność: M*
  - **Cel:** Ożywić trybuny zgodnie z typem zawodów.
  - **Zakres:** CrowdSystem instancjonuje sylwetki, flagi i billboardy. Frekwencja zależy od sesji, reakcje i audio od skoku, zwycięstwa i rekordu.
  - **DoD / akceptacja:** Trening ma pustą lub ograniczoną widownię, pojedyncze zdarzenie wyzwala jedną reakcję.
  - **Testy:** Porównanie trening/finał oraz ponowione zdarzenie rekordu z CAR-09.
- [ ] **CONTENT-09 — Pogoda, chorągiewki i światła stadionu** `P1` · *Zależy od: CONTENT-04, HILL-10, RULE-03* · *Złożoność: M*
  - **Cel:** Zachować czytelność linii latem, zimą i po zmroku.
  - **Zakres:** Materiały sezonowe, niebo, mgła, opady, światło słoneczne i reflektory. Chorągiewki próbkują lokalny WindField.
  - **DoD / akceptacja:** Zmiana pory dnia lub jakości opadu pozostawia ten sam pomiar wiatru i wynik.
  - **Testy:** Zima/lato, zachód/noc, wiatr z dwóch stron i powtórka zdarzenia pogodowego.
- [ ] **CONTENT-10 — Presety i budżety sceny** `P1` · *Zależy od: CONTENT-05, CONTENT-08, CONTENT-09* · *Złożoność: M*
  - **Cel:** Skalować scenę od Low do Ultra.
  - **Zakres:** Ustaw gęstość widowni i roślin, LOD terenu, zasięg, billboardy, pogodę, cienie i światła. Cache z wersją profilu i generatora.
  - **DoD / akceptacja:** Zmiana presetu zachowuje skoczka, wynik i rozkład bazowych instancji. Culling odrzuca niewidoczne partie.
  - **Testy:** Profil CPU/GPU i VMA dla czterech presetów, przełączenie widoku oraz usunięcie skoczni.
- [ ] **CONTENT-11 — Otoczenie referencyjne Wielkiej Krokwi** `P1` · *Zależy od: CONTENT-07, CONTENT-09, HILL-06* · *Złożoność: M*
  - **Cel:** Sprawdzić rozpoznawalność lokalizacji w skali gry.
  - **Zakres:** Złóż teren, widok gór, układ trybun, wieżę i otoczenie z profilu Zakopanego. Odnotuj źródła, wersję i przybliżenia. Ten sam pakiet przyjmie następne lokalizacje.
  - **DoD / akceptacja:** Autor porównuje widoki z trzech punktów referencyjnych i publikuje różnice. Sportowe K, HS i pomiar zachowują wartości testowe.
  - **Testy:** Zima i lato, noc, widok boczny, perspektywa zawodnika oraz kontrola manifestu danych.

---

## E12: Audyt zgodności FIS 2026/27 (P1)

- [ ] **FIS-01 — Macierz wymagań (Traceability Matrix)** `P1` · *Zależy od: RULE-01, FMT-05, RANK-06, RULE-09*
  - **Zakres:** Przypisanie identyfikatorów (np. `ICR-422.1`, `ICR-430`, `ICR-454`) do konkretnych modułów kodu, plików `Ruleset` i testów; zapis dat publikacji dokumentów FIS [1–7].
  - **DoD:** 100% reguł trybu oficjalnego ma przypisany test i źródło.
- [ ] **FIS-02 — Rozstrzygnięcie niejednoznaczności redakcyjnych** `P1` · *Zależy od: FIS-01*
  - **Zakres:** Weryfikacja i udokumentowanie rozbieżności w dokumentach listopadowych 2026 (m.in. limity kwalifikacji PŚ kobiet 50 vs 40, szczegóły High Five, wyjątki remisów/finałów sezonu, limity sprzętu i sankcje 2026/27).
  - **DoD:** Niezweryfikowane warianty są jawnie wyłączone lub przeniesione do trybu *custom*.
- [ ] **FIS-03 — Testy „złotego wzorca” na protokołach FIS** `P1` · *Zależy od: FIS-01, FIS-02*
  - **Zakres:** Import danych wejściowych z co najmniej 10 oficjalnych protokołów różnych formatów oraz przypadków zmian belki; automatyczne porównanie not, kompensacji, sumy, miejsca i awansu.
  - **DoD:** 100% zgodności na zweryfikowanych protokołach; zmiany reguł zapisywane wyłącznie jako nowe wersje.

---

## E13: QA, optymalizacja i publikacja (P1)

- [ ] **QA-01 — Pełny zestaw testów automatycznych** `P1` · *Zależy od: FIS-03, CAR-05*
  - **Zakres:** Unit testy (scoring, formaty, quota), property testy (geometria skoczni, wiatr, sortowanie), integration testy (konkurs, zapis SQLite).
  - **DoD:** Zielony pakiet `ctest` w trybie Debug i Release.
- [ ] **QA-02 — Stress-testy, fuzzing i sanityzery** `P1` · *Zależy od: QA-01*
  - **Zakres:** 1000 konkursów headless, wielosezonowa kariera, fuzzing uszkodzonych plików JSON (`HillDefinition`, `Ruleset`, kalendarze), build z `ASan`/`UBSan`, pełna walidacja Vulkan.
  - **DoD:** Zero crashy, wycieków pamięci, UB i błędów validation layers.
- [ ] **QA-03 — Benchmark wydajności i testy rozdzielczości** `P1` · *Zależy od: CONTENT-05*
  - **Zakres:** Profilowanie CPU, GPU i pamięci na ustalonej konfiguracji referencyjnej; testy 720p, 1080p, 4K, resize i minimize.
  - **DoD:** Stabilne 60 FPS przy 1080p bez mikroprzycięć podczas lotu i lądowania.
- [ ] **QA-04 — Testy użytkowników końcowych** `P1` · *Zależy od: QA-03, CAR-06*
  - **Zakres:** Sesje testowe w 3 profilach: gracz początkujący, fan skoków narciarskich, gracz na kontrolerze; zbieranie zgłoszeń z seedem, eventem i numerem builda.
  - **DoD:** Zamknięte wszystkie otwarte błędy P0 i blokery użyteczności.
- [ ] **REL-01 — Paczki wydawnicze Windows i Linux** `P1` · *Zależy od: QA-02, QA-04, QA-05, QA-06, QA-07*
  - **Zakres:** Build Release, instalatory/archiwa dla Windows i Linux, pliki licencji i źródeł, instrukcja sterowania, opcja resetu ustawień i mechanizm raportowania błędów.
  - **DoD:** Poprawna instalacja i uruchomienie na czystym systemie (Windows i Linux).
- [ ] **REL-02 — Materiały sklepowe i publikacja** `P1` · *Zależy od: REL-01*
  - **Zakres:** Wersja Demo / Early Access lub 1.0, changelog, strona sklepu i legalne materiały promocyjne, jawne oznaczenie brakujących/customowych funkcji; ewentualna integracja Steam dopiero na stabilnym buildzie.
  - **DoD:** Spełniony cały **Release Gate** (zero P0, zweryfikowane formaty, lista licencji, stabilny zapis, test GPU).

- [ ] **QA-05 — Macierz predykcji sportowej** `P1` · *Zależy od: FIS-03, COMP-08, FMT-07, FMT-08, RANK-03* · *Złożoność: M*
  - **Cel:** Potwierdzić minimalność progów na danych niezależnych od kodu.
  - **Zakres:** Scenariusze T01–T18 z dodatku do roadmapy, w tym cykle niższe i letnie. Porównaj prognozę i nienaruszony wynik oficjalny.
  - **DoD / akceptacja:** Każda wspierana komórka ma źródło, oczekiwany wynik i raport Windows/Linux.
  - **Testy:** Ręczne rachunki i protokoły referencyjne z akceptacją drugiego czytelnika.
- [ ] **QA-06 — Regresja obrazu, zapisu i wydajności** `P1` · *Zależy od: CAR-10, CONTENT-10, CONTENT-11, QA-03* · *Złożoność: M*
  - **Cel:** Zamknąć kryteria T19–T34 bez zależności od produkcyjnego serwera.
  - **Zakres:** Zestaw deterministycznych scen, zapisów i replayów, dostawca testowy oraz ślady CPU/GPU. Windows i Linux.
  - **DoD / akceptacja:** Raport porównuje wyniki, bufor klatki, zasoby i czasy na konfiguracji referencyjnej i słabszej.
  - **Testy:** Kalibracja poza zakresem, brak sieci, wykluczenia, pogoda, gęsta widownia i przełączenie presetów.

- [ ] **QA-07 — Odbiór i balans rotacji wielosezonowej** `P1` · *Zależy od: CAR-03, CAR-04, CAR-06, CAR-15, CAR-16, CAR-17, QA-02* · *Złożoność: M*
  - **Cel:** Sprawdzić legalność, tempo zmian oraz koszt obsługi wszystkich federacji.
  - **Zakres:** Uruchom przypadki K01–K17 z roadmapy, porównaj zapisy, tryb zwykły i szybki, zbadaj rotację na ustalonych seedach. Raport zawiera wersję polityki, sprzęt i najdroższy przegląd.
  - **DoD / akceptacja:** Zero nielegalnych lub podwójnych startów. Progi balansu i regresji wydajności zamrożone przed pomiarem spełnione na obu platformach.
  - **Testy:** Windows/Linux, kilka sezonów, migracja, OFF→ON, powtórzenie z tym samym seedem, budżet czasu i pamięci.
  - [ ] **QA-07.1 — Jednostkowe dane odniesienia.** Porównaj arytmetykę oceny, uprawnienia i przydział z obliczeniem 0,715, artykułami i listą P3 z roadmapy.
  - [ ] **QA-07.2 — Integracja i integralność zapisów.** Przeprowadź K01–K15 przez normalne wejścia kariery. Porównaj niezależnie przygotowane listy, decyzje, historię i komunikaty.
  - [ ] **QA-07.3 — Symulacja wielosezonowa.** Przeprowadź K16 dla wszystkich federacji i sprawdź brak nielegalnych zgłoszeń dla każdego z 20 ziaren.
  - [ ] **QA-07.4 — Balans częstotliwości zmian.** Po QA-07.3 porównaj miary rotacji i retencji z przedziałami uzgodnionymi przed próbą oraz opisz różnice pięciu profili.
  - [ ] **QA-07.5 — Koszt szybkiej symulacji.** W K17 porównaj czas, pamięć i identyczność decyzji na Windows/Linux z zapisanymi budżetami dla konfiguracji odniesienia.

---

## E14: Po premierze (P2)

- [ ] **P2-01 — Architektura serwera autorytatywnego i determinizmu sieciowego** `P2` · *Zależy od: REL-01*
- [ ] **P2-02 — Multiplayer, ligi online, globalne rankingi i anti-cheat** `P2` · *Zależy od: P2-01*
  - **Rozszerzenie 1.1:** Ranking realizowany przez P2-04–06. Zamknięcie zakresu rankingu wymaga ich odbioru; ligi i multiplayer zachowują odrębny zakres.
- [ ] **P2-03 — Warsztat modów i paczki kolejnych sezonów** `P2` · *Zależy od: REL-02, CONTENT-04*

- [ ] **P2-04 — API rankingu rekordów** `P2` · *Zależy od: P2-01, RANK-08, CAR-07* · *Złożoność: M*
  - **Cel:** Udostępnić produkcyjnego dostawcę WR w ramach P2-02.
  - **Zakres:** Uwierzytelniony zapis próby z idempotency key, odczyt listy i rekordu kategorii, kolejka weryfikacji.
  - **DoD / akceptacja:** Nowa próba pozostaje oczekująca do werdyktu. Ponowienie nie duplikuje wpisu.
  - **Testy:** Testy kontraktu, autoryzacji, błędów sieci i separacji kategorii.
- [ ] **P2-05 — Serwerowa weryfikacja skoku** `P2` · *Zależy od: P2-04, REPLAY-01, RANK-07* · *Złożoność: L*
  - **Cel:** Publikować wyłącznie zweryfikowane rekordy.
  - **Zakres:** Waliduj metadane i odtwórz próbę na przypiętej wersji symulacji z wejść i warunków. Próbki obrazu służą do inspekcji. Kwarantanna rozbieżności i log decyzji.
  - **DoD / akceptacja:** Klient nie zatwierdza własnego rekordu. Serwer odrzuca niezgodną geometrię, fizykę i mody.
  - **Testy:** Powtórzenie zgłoszenia, zmieniony dystans, brak danych i poprawna próba kontrolna.
- [ ] **P2-06 — Synchronizacja WR i cache** `P2` · *Zależy od: P2-05, CAR-09, CAR-10* · *Złożoność: M*
  - **Cel:** Udostępnić zweryfikowane złote linie po synchronizacji.
  - **Zakres:** Ostatni potwierdzony wynik z czasem pobrania, kolejka retry z backoff, unieważnienie cache po zmianie kategorii.
  - **DoD / akceptacja:** Offline wyświetla oznaczony ostatni odczyt lub brak danych. Nowe WR trafia do przyszłych migawek.
  - **Testy:** Offline, stary cache, utrata połączenia podczas wysyłki i odtworzenie dawnej powtórki.

---

## Pierwszy Sprint — Checklist startowy (Sesje 01–10)

Bezpośrednia kolejność zadań do wrzucenia na start do tablicy zadań (odpowiada zadaniom z E0–1 i początku E2):

1. `ENV-01` — Repo, CMakePresets, vcpkg, pusty test `ski_sim` w `ctest`.
2. `PLAT-01` — SDL3 + `AppLoop` (czyste zamykanie okna).
3. `VK-01` — Instance, debug messenger, surface, wybór GPU + log funkcji 1.3.
4. `VK-02` — Device, kolejki, swapchain i resize.
5. `VK-03` — Command buffers, fences, semafory, czyszczenie koloru.
6. `VK-04` — Shadery SPIR-V, pipeline, pierwszy trójkąt bez błędów walidacji.
7. `VK-05` — VMA, vertex/index/depth buffer, sześcian 3D.
8. `SCN-01` — Kamera GLM + input (swobodny ruch).
9. `HILL-01` — `ski_sim` + `HillDefinition` + walidator JSON w testach bez GPU.
10. `HILL-03` *(+ `HILL-02`)* — Próbkowanie profilu, `MeshData` i pierwszy render zeskoku.

## Epic Graphics Overhaul

Zakopane HS140 jest pierwszą referencją uproszczonego realizmu. [Audyt](GRAPHICS_AUDIT.md) i [zadania implementacyjne GFX-01–20, zależności, testy i status](docs/graphics/ROADMAP.md) rozwijają dotychczasowe etapy VK, HILL, CONTENT, PHYS i QA.

## Epic Flight Physics & Procedural Animation Overhaul

Przebudowa rozwija PHYS-01–07, CONTENT-03, RULE-03/06, AI-02 i REPLAY-01 bez tworzenia równoległych systemów. Kolejność: fundament wejścia i szkieletu, poza i IK, sterowanie lotem, aerodynamika nart, lądowanie, integracja i walidacja. [Audyt i stan etapów](docs/physics/procedural-animation.md).

- [x] **ANIM-01 — Audyt, szkielet, fixed timestep i relative mouse** `P0` · *Zależy od: PHYS-01, PHYS-06*
  - **Zakres:** Zweryfikuj rzeczywisty GLB, hierarchię, inverse bind matrices i skinning GPU; zachowaj istniejącą mapę 14 kości. Ruch myszy jest względny, zbierany raz na klatkę i niezależny od substepów. Dodaj czułość, odwrócenie Y oraz limit substepów.
  - **DoD / testy:** Brak mnożenia mouse delta przez dt ani powtarzania go w substepach; reset zachowuje ustawienia; 30/60/144/240 FPS dają ten sam skumulowany ruch; build i regresja PHYS-01–06 przechodzą.
- [x] **ANIM-02 — Proceduralna poza i dynamika stawów** `P0` · *Zależy od: ANIM-01*
  - **Zakres:** Dodaj pełny stan docelowy i bieżący stawów, ograniczenia anatomiczne, prędkości kątowe oraz stabilny spring-damper. Każdą klatkę buduj od pozycji referencyjnej, bez narastających macierzy i bez klipów animacyjnych.
  - **DoD / testy:** Ograniczenia kątów i prędkości działają, kończyny zachowują długość, przejścia są płynne, a wynik jest niezależny od FPS.
- [x] **ANIM-03 — IK, wiązania i kontakt nart** `P0` · *Zależy od: ANIM-02*
  - **Zakres:** Rozbuduj istniejącą analityczną Two-Bone IK o jawnie ustalone mocowania butów i nart, ograniczenia stóp oraz kontakt dziobu, środka i tyłu obu nart.
  - **DoD / testy:** Buty nie odrywają się od wiązań, narty nie przenikają zeskoku, swept collision zachowuje pomiar odległości i działa przy dużych prędkościach.
- [x] **ANIM-04 — Przejście do lotu i aktywne sterowanie ciałem** `P0` · *Zależy od: ANIM-02*
  - **Zakres:** Rozdziel docelowe pochylenie ciała od orientacji nart; dodaj proceduralne wybicie, kładzenie się na narty, płynny styl V oraz ograniczenia rąk i głowy. Ruch myszy steruje stawami, a nie bezpośrednio całym rootem.
  - **DoD / testy:** Brak natychmiastowej idealnej pozy; korekty działają przez cały lot; wczesna/agresywna poza pogarsza warunki przez model fizyczny, nie sztuczną karę.
- [x] **ANIM-05 — Niezależne narty i rozbudowana aerodynamika** `P0` · *Zależy od: ANIM-04, PHYS-04*
  - **Zakres:** Dodaj osobny ograniczony stan pitch/yaw/roll obu nart, bezwładność, momenty i kąt natarcia względem lokalnego przepływu. Rozdziel wpływ ciała i nart bez podwójnego naliczania sił. Oscylacje wynikają z dynamiki, nie z sinusa czasu.
  - **DoD / testy:** Narty reagują na sterowanie i wiatr, zachowują stabilność liczbą, a błędy kształtują trajektorię przez siły i momenty. Parametry prototypowe są jawnie opisane jako niekalibrowane.
- [x] **ANIM-06 — Przygotowanie do lądowania i telemark** `P0` · *Zależy od: ANIM-03, ANIM-05, PHYS-05*
  - **Zakres:** Przewiduj kontakt z profilu, prędkości i orientacji; płynnie przygotowuj tułów, nogi, ramiona i narty. Telemark oraz amortyzacja wynikają z IK i stanu fizycznego, nie wyłącznie z przycisku.
  - **DoD / testy:** Za wczesne i za późne przygotowanie ma konsekwencje fizyczne; telemark, lądowanie równoległe, upadek i `fall_line_status()` pozostają zgodne z zasadami gry.
- [x] **ANIM-07 — Pogoda, trudność, AI i powtórki** `P1` · *Zależy od: ANIM-06, RULE-03, AI-02, REPLAY-01*
  - **Zakres:** Zasil fizykę płynnym deterministycznym `WindField`; dodaj Arcade/Simulation/Hardcore jako kontrolery, nie ukryte premie do siły. AI używa tych samych wejść i ograniczeń, a powtórka zachowuje seed, wersję i stan.
  - **DoD / testy:** Pogoda jest powtarzalna, rekompensata nie zmienia trajektorii, AI nie omija fizyki, powtórka nie losuje nowych turbulencji, a tryby mają rozróżnialne rekordy.
  - **Wynik:** [Sterowanie, wiatr i zapis CBOR](docs/physics/procedural-animation.md#anim-07--pogoda-trudność-ai-i-powtórki). Gra i CLI obsługują te same kontrolery oraz pliki powtórek.
- [x] **ANIM-08 — Debug HUD, konfiguracja i końcowa walidacja** `P1` · *Zależy od: ANIM-02–07*
  - **Zakres:** Dodaj diagnostykę pozy, przepływu, momentów i kontaktu, wersjonowane profile fizyki oraz reset konfiguracji. Renderer Vulkan wyłącznie prezentuje wynik symulacji.
  - **DoD / testy:** Przechodzą testy jednostkowe, integracyjne i wizualne na skoczniach normalnych, dużych i mamucich przy 30/60/144/240 FPS; brak błędów Vulkan Validation Layers i aktywnych alokacji VMA po zamknięciu.
  - **Wynik:** [HUD, profile i końcowa macierz](docs/physics/procedural-animation.md#anim-08--debug-hud-konfiguracja-i-końcowa-walidacja). CTest 3/3, 12/12 przebiegów bez i z `-Capture`, identyczne hashe CBOR przy czterech FPS oraz 0 błędów Vulkan i alokacji VMA.
