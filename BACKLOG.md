# Backlog Produkcyjny — Skoki narciarskie 2026/2027

Backlog opracowany na podstawie [01_Skoki_narciarskie_Dokumentacja_projektu (2).pdf](01_Skoki_narciarskie_Dokumentacja_projektu%20(2).pdf) oraz [02_Skoki_narciarskie_Roadmap.pdf](02_Skoki_narciarskie_Roadmap.pdf) (wersja 1.0, 29.11.2026).  
**Zasada pracy:** jedno zadanie = mały commit + test + dowód ukończenia (log, zrzut ekranu lub wynik CLI). Nie rozpoczynaj zadania z niespełnioną zależnością.

---

## Przegląd Epików i Kamieni Milowych

| Kamień milowy | Epik / Etap | Priorytet | Szacunek (1 os.) | Główne wyjście |
| :--- | :--- | :--- | :--- | :--- |
| **Fundament** | E0–1: Środowisko i pierwsza klatka | P0 | 2–4 tyg. | Czysty build Win/Linux, stabilny Vulkan 1.3, testy `ski_sim` bez GPU |
| **Fundament** | E2: Generator skoczni | P0 | 4–7 tyg. *(z E3)* | Profil 2D/3D, kolizje i pomiar z jednego źródła |
| **Fundament** | E3: Pierwszy grywalny skok | P0 | *(razem z E2)* | Powtarzalny skok 120 Hz od belki do wybiegu + kalibracja |
| **MVP** | E4: Punktacja, pogoda i jury | P0 | 3–5 tyg. *(z E5)* | `ScoringEngine`, `WindField`, `GateService`, `StartController` w CLI |
| **MVP** | E5: HUD i MVP | P0 | *(razem z E4)* | Renderer 2D, menu, HUD, dźwięk, testy na 5 graczach |
| **Vertical Slice** | E6–7: Konkurs indywidualny, AI i replay | P0 | 3–5 tyg. | Pełny weekend zawodów z botami headless i odtwarzaczem replay |
| **Wersja 1.0** | E8: Duety, drużyny, KO i High Five | P1 | 4–7 tyg. *(z E9)* | Strategie formatów drużynowych, par KO, grup, MŚ/lotów |
| **Wersja 1.0** | E9: Puchary, rankingi i limity | P1 | *(razem z E8)* | `RankingLedger`, `QuotaService`, WRL/CRL/ICRL, kalendarz 2026/27 |
| **Wersja 1.0** | E10: Kariera i trwały zapis | P1 | 5–9 tyg. *(z E11)* | SQLite z migracjami, tryby kariery skoczka, trenera i obserwatora |
| **Wersja 1.0** | E11: Edytor, skocznie i oprawa | P1 | *(razem z E10)* | `Hill Editor`, biblioteka obiektów, art kit low-poly, mody, LOD |
| **Wersja 1.0** | E12: Audyt zgodności FIS 2026/27 | P1 | 3–6 tyg. *(z E13)* | Weryfikacja z min. 10 oficjalnymi protokołami FIS |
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
- [ ] **HILL-06 — Pierwsza realna skocznia referencyjna (Zakopane)** `P0` · *Zależy od: HILL-04, HILL-05*
  - **Zakres:** Wprowadzenie profilu Wielkiej Krokwi (K125 / HS140) na bazie dokumentacji homologacyjnej lub jawne oznaczenie profilu jako przybliżony przy braku pełnych danych.
  - **DoD:** Raport różnic i źródeł; poprawne K/HS, belki i kąty względem danych źródłowych.

---

## E3: Pierwszy grywalny skok (P0)

> [!NOTE]
> Fizyka MVP działa w płaszczyźnie pionowej z lekkim balansem bocznym (pełniejsze 3D w kolejnych iteracjach).

- [ ] **PHYS-01 — Rdzeń pętli 120 Hz i maszyna stanów skoku** `P0` · *Zależy od: HILL-04*
  - **Zakres:** Stały krok `fixedDt = 1/120 s`, akumulator z `clamp(frameTime, 0.0, 0.25)`, produkcja niemutowalnych snapshotów i interpolacja do renderera, rejestracja inputu per tick. Stany: `OnGate → Inrun → Takeoff → Flight → Landing → Outrun → Finished` (+ `Fall` i `Cancelled`) ze zdarzeniami wejścia/wyjścia.
  - **DoD:** Symulacja działa niezależnie w CLI/testach (30/60/144 FPS dają wynik w przyjętej tolerancji dla tego samego inputu).
- [ ] **PHYS-02 — Fizyka najazdu i przejścia przez próg** `P0` · *Zależy od: PHYS-01*
  - **Zakres:** Pozycja `s` po krzywej najazdu, prędkość styczna `v`, przyspieszenie `g·sin(α) − μ·g·cos(α) − opór/m`, integracja półjawnym Eulerem. Belka ustawia początkowe `s`, nie gotową prędkość.
  - **DoD:** Wyższy numer belki (dłuższy najazd) daje wyższą prędkość na progu (w km/h) w identycznych warunkach.
- [ ] **PHYS-03 — Okno wybicia i sylwetka kinematyczna** `P0` · *Zależy od: PHYS-02*
  - **Zakres:** Okno czasowe wybicia (widoczne w trybie łatwym, ukryte w trudnym), impuls zależny od błędu czasowego i cech zawodnika, kinematyczna sylwetka skoczka i nart.
  - **DoD:** Idealne vs spóźnione wybicie daje wyraźnie inną trajektorię i odległość bez teleportacji.
- [ ] **PHYS-04 — Lot aerodynamiczny (`CL` / `CD`)** `P0` · *Zależy od: PHYS-03*
  - **Zakres:** Prędkość względem powietrza `u = v − W`, siły nośna i oporu z krzywych zależnych od kąta natarcia i rozstawu nart, grawitacja, ograniczenia i tłumienie balansu bocznego, `safeNormalize` i clamp prędkości.
  - **DoD:** Stabilny lot bez wybuchów numerycznych i `NaN` w skrajnych kątach natarcia.
- [ ] **PHYS-05 — Lądowanie, telemark, upadek i wybieg** `P0` · *Zależy od: PHYS-04*
  - **Zakres:** `swept collision` z profilem zeskoku i interpolacją czasu kontaktu; ocena prędkości normalnej, pochylenia i timingu telemarku (lądowanie telemarkiem, obunóż lub upadek); pomiar odległości z regulaminowym zaokrągleniem; hamowanie na wybiegu.
  - **DoD:** Brak przenikania przez zeskok przy dużych prędkościach; wykrycie linii upadku jako granicy oceny upadku.
- [ ] **PHYS-06 — Sterowanie, kamery skoku i debug wykresy** `P0` · *Zależy od: PHYS-05, HILL-05*
  - **Zakres:** Mapowanie wejścia (Spacja: start/wybicie, mysz lub W/S: pochylenie, A/D: balans, przycisk: telemark), reset skoku, kamery (boczna, śledząca, z belki, TV), podstawowe animacje oraz okno Dear ImGui z wykresem `v`, wysokości, kąta natarcia i sił.
  - **DoD:** Gracz potrafi poprawić wynik po kilku próbach; 100 kolejnych skoków bez zawieszenia.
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
  - **Zakres:** 5 sędziów oceniających lot, lądowanie (po linii upadku) i wybieg z potrąceniami i połówkami punktów, odrzucenie najwyższej i najniższej noty; obsługa statusów `DSQ`, `DNS`, `DNF` (upadek nie wymusza DSQ).
  - **DoD:** Testy jednostkowe odrzucania skrajnych not, potrąceń za brak telemarku/upadek oraz statusów.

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
- [ ] **UI-05 — `LineToBeatService`** `P0` · *Zależy od: UI-04, RULE-02*
  - **Zakres:** Rozwiązanie nierówności sumy punktów względem aktualnego lidera przy prognozie stylu i kompensacji (z odjęciem 1. serii w finale), przeliczenie na oznaczenie profilu skoczni i obsługa skoków poza zakresem.
  - **DoD:** Linia „do prowadzenia” wyświetla się na zeskoku i jest oznaczona jako szacunek.
- [ ] **UI-06 — Udźwiękowienie podstawowe (`miniaudio`)** `P0` · *Zależy od: PHYS-06, PLAT-01*
  - **Zakres:** Dźwięk najazdu, szum wiatru zależny od prędkości, dźwięk lądowania, sygnały świetlne startu.
  - **DoD:** Audio nie powoduje przycięć pętli 120 Hz ani błędów przy wielokrotnym restarcie skoku.
- [ ] **GATE-MVP — MVP Release Gate (testy zewnętrzne)** `P0` · *Zależy od: UI-02, UI-04, UI-05, UI-06*
  - **Zakres:** Przygotowanie stabilnego builda + instrukcji sterowania; zebranie min. 5 testerów (każdy po min. 10 skoków) oraz ankiety (sterowanie, odczucie odległości, czytelność wyniku, trudność); usunięcie awarii i rozbieżności punktacji.
  - **DoD:** Zamknięte wszystkie błędy krytyczne z testów przed otwarciem E6–7.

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
- [ ] **AI-01 — Profile zawodników AI i skorelowana forma** `P0` · *Zależy od: COMP-01*
  - **Zakres:** Cechy 0–100 (najazd, wybicie, aerodynamika, balans, telemark, odporność na presję, stabilność, preferowany typ skoczni) oraz forma losowana z korelacją czasową (nie niezależnie co skok).
  - **DoD:** Zawodnicy o lepszych cechach i formie statystycznie wygrywają serie testowe.
- [ ] **AI-02 — Kontroler AI na wspólnym `PhysicsCore`** `P0` · *Zależy od: AI-01, PHYS-05*
  - **Zakres:** Regulator sterujący najazdem, wybiciem, lotem i lądowaniem przez tę samą fizykę co gracz, z szumem/błędem wynikającym z cech i presji.
  - **DoD:** Realistyczny rozkład odległości i not botów na skoczni kalibracyjnej.
- [ ] **AI-03 — Symulacja batchowa headless i opcjonalny tryb szybki** `P0` · *Zależy od: AI-02, COMP-04*
  - **Zakres:** Uruchamianie konkursów bez GPU z deterministycznym seedem per skok; opcjonalny skalibrowany model statystyczny przechodzący przez ten sam `ScoringEngine`.
  - **DoD:** 100 konkursów headless bez duplikatów i nienaturalnych wyników; spełniony benchmark szybkości (np. 100 skoków `< 5 s`).
- [ ] **REPLAY-01 — Rejestr próbek powtórek** `P0` · *Zależy od: PHYS-01*
  - **Zakres:** Zapis próbek pozycji/trajektorii, stanu animacji, czasu i zdarzeń skoku (bez zakładania identyczności float między różnymi CPU).
  - **DoD:** Rozmiar bufora replay zoptymalizowany pod cały konkurs lub ostatnie skoki.
- [ ] **REPLAY-02 — Odtwarzacz replay w grze** `P0` · *Zależy od: REPLAY-01, UI-02*
  - **Zakres:** Odtwarzanie skoku po zakończeniu próby: pauza, przewijanie osi czasu, przełączanie kamer (TV, z belki, boczna, śledząca).
  - **DoD:** Odtworzenie dowolnego skoku z konkursu Vertical Slice z płynną interpolacją.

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

---

## E9: Puchary, rankingi i limity (P1)

- [ ] **RANK-01 — `RankingLedger` i tabele punktowe** `P1` · *Zależy od: COMP-04*
  - **Zakres:** Księga transakcji punktowych z unikatowym kluczem `(eventId, rankingId, entryId)`; konfiguracja tablicy 30 miejsc (100..1), Team (400..50) i Super Team (200..10).
  - **DoD:** Remis 1. miejsca daje po 100 pkt i kolejne miejsce 3. (60 pkt); ponowna publikacja eventu nie dodaje punktów.
- [ ] **RANK-02 — Klasyfikacje PŚ, Puchar Narodów i Turnieje** `P1` · *Zależy od: RANK-01, FMT-06*
  - **Zakres:** PŚ generalny M/W, loty, U23 (weryfikacja rocznika), Puchar Narodów (indywidualne + drużynowe), klasyfikacje turniejowe (z sumy not, nie punktów PŚ) oraz tie-break sezonu właściwy dla cyklu.
  - **DoD:** Zgodność obliczeń z oficjalnymi zasadami punktacji PŚ i turniejów.
- [ ] **RANK-03 — Niższe cykle i SGP** `P1` · *Zależy od: RANK-01*
  - **Zakres:** COC M, ICOC W, FIS Cup M, SGP M/W z rozdzieleniem rankingów letnich i zimowych oraz obsługą grup narodowych tam, gdzie obowiązują.
  - **DoD:** Niezależne tabele i limity dla każdego cyklu i sezonu.
- [ ] **RANK-04 — Rankingi kroczące (`WRL/CRL/ICRL`) i `QuotaService`** `P1` · *Zależy od: RANK-03*
  - **Zakres:** Kroczące okresy rankingowe (niezerowane na początku zimy), budowanie snapshotu limitów na granicy okresu, limity gospodarzy, weryfikacja indywidualnych uprawnień zawodnika (a nie tylko wolnego miejsca kadry), bonusy z niższej ligi i awanse FC→COC→WC.
  - **DoD:** Wynik pojedynczego konkursu nie zmienia limitów w środku okresu; testy na granicy okresów przechodzą.
- [ ] **RANK-05 — Importer kalendarzy 2026/27** `P1` · *Zależy od: RANK-02, RANK-03*
  - **Zakres:** Import CSV/JSON osobnych kalendarzy WC M/W, SGP, COC/ICOC/FIS Cup z metadanymi (`hillId`, kategoria, płeć, `formatId`, `periodId`, turniej, nawierzchnia, status, wersja zasad); obsługa konfliktów dat, przesunięć, anulowań i zawodów równoległych.
  - **DoD:** Zmiana pliku kalendarza nie nadpisuje rozpoczętej kariery; raport pokrycia skoczni.
- [ ] **RANK-06 — Rekordy, statystyki i macierz kompletności** `P1` · *Zależy od: RANK-05*
  - **Zakres:** Rekordy skoczni, PB/SB, zwycięstwa, podia, medale, filtry historii (rok, cykl, płeć, kraj, obiekt) oraz wygenerowanie macierzy coverage (`seria × płeć × format × ranking × limit × źródło` ze statusami `VERIFIED/TODO/NOT APPLICABLE`).
  - **DoD:** Pełna macierz bez nieoznakowanych komórek.

---

## E10: Kariera i trwały zapis (P1)

- [ ] **CAR-01 — Schemat SQLite i system migracji** `P1` · *Zależy od: RANK-01, COMP-01*
  - **Zakres:** Tabele z kluczami obcymi: `athlete`, `nation`, `hill`, `event`, `entry`, `round`, `jump`, `score`, `jury_decision`, `result`, `ranking_ledger`, `quota_snapshot`, `save_meta`; wersjonowane migracje schematu.
  - **DoD:** Testy migracji ze starszej wersji bazy oraz integralności kluczy obcych.
- [ ] **CAR-02 — `CareerController` i system kontroli/sankcji** `P1` · *Zależy od: CAR-01, RANK-04, AI-03*
  - **Zakres:** Przebieg kalendarza, symulacja dni, rozwój umiejętności i skorelowana forma, selekcja między cyklami, weryfikacja limitów i prawa startu; obsługa statusów kontroli sprzętu (narty, kombinezon, masa/BMI, DSQ, sankcje z osobnych tabel sezonowych bez przypisywania fikcyjnych naruszeń prawdziwym osobom).
  - **DoD:** Pełny sezon 2026/27 przechodzi headless od początku do końca z przeniesieniem historii.
- [ ] **CAR-03 — Tryb trenera reprezentacji** `P1` · *Zależy od: CAR-02, FMT-03*
  - **Zakres:** Nominacje kadry w granicach limitów, przypisywanie do cykli i grup, składy duetów/drużyn, zarządzanie treningiem, preferencje startowe oraz decyzja o obniżeniu belki podczas zawodów.
  - **DoD:** Gracz może poprowadzić reprezentację przez pełny weekend drużynowy i indywidualny.
- [ ] **CAR-04 — Tryb skoczka oraz tryb obserwatora** `P1` · *Zależy od: CAR-02*
  - **Zakres:** *Kariera skoczka:* sterowanie własnymi skokami, symulacja reszty stawki, wyważony rozwój bez „magicznego” skoku parametrów, awans z FC/COC do PŚ. *Obserwator/organizator:* symulacja konkursu, ręczne zmiany belki jako jury, kamery, przerwy i statystyki.
  - **DoD:** Oba tryby grywalne przez cały sezon bez blokad UI.
- [ ] **CAR-05 — Zapis transakcyjny, autosave i odporność na mody** `P1` · *Zależy od: CAR-01*
  - **Zakres:** Transakcje atomowe, autosave przed/po konkursie i po każdej rundzie, backup poprzedniego zapisu, zapisywanie wersji reguł, profili, seeda i stanu RNG/kolejki.
  - **DoD:** Zapis w połowie konkursu i ponowne wczytanie daje identyczny przebieg w tym buildzie; awaria w trakcie zapisu nie psuje poprzedniego save’a; edycja modów nie mutuje trwającej kariery.
- [ ] **CAR-06 — UI kariery i podsumowanie sezonu** `P1` · *Zależy od: CAR-03, CAR-04, RANK-06*
  - **Zakres:** Dashboard kariery, kalendarz, zakładki klasyfikacji i statystyk, karta skoczka, ekran podsumowania sezonu i przejście do nowego sezonu z zachowaniem historii.
  - **DoD:** Ręczne rozegranie krótkiego sezonu od otwarcia po podsumowanie końcowe.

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
- [ ] **CONTENT-05 — Optymalizacja renderera** `P1` · *Zależy od: CONTENT-03, CONTENT-04*
  - **Zakres:** Instancing drzew i publiczności, frustum culling, prosty LOD, ograniczenie draw calls, usunięcie zbędnych efektów.
  - **DoD:** Spełniony cel 60 FPS @ 1080p na docelowej konfiguracji testowej.

---

## E12: Audyt zgodności FIS 2026/27 (P1)

- [ ] **FIS-01 — Macierz wymagań (Traceability Matrix)** `P1` · *Zależy od: RULE-01, FMT-05, RANK-06*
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
- [ ] **REL-01 — Paczki wydawnicze Windows i Linux** `P1` · *Zależy od: QA-02, QA-04*
  - **Zakres:** Build Release, instalatory/archiwa dla Windows i Linux, pliki licencji i źródeł, instrukcja sterowania, opcja resetu ustawień i mechanizm raportowania błędów.
  - **DoD:** Poprawna instalacja i uruchomienie na czystym systemie (Windows i Linux).
- [ ] **REL-02 — Materiały sklepowe i publikacja** `P1` · *Zależy od: REL-01*
  - **Zakres:** Wersja Demo / Early Access lub 1.0, changelog, strona sklepu i legalne materiały promocyjne, jawne oznaczenie brakujących/customowych funkcji; ewentualna integracja Steam dopiero na stabilnym buildzie.
  - **DoD:** Spełniony cały **Release Gate** (zero P0, zweryfikowane formaty, lista licencji, stabilny zapis, test GPU).

---

## E14: Po premierze (P2)

- [ ] **P2-01 — Architektura serwera autorytatywnego i determinizmu sieciowego** `P2` · *Zależy od: REL-01*
- [ ] **P2-02 — Multiplayer, ligi online, globalne rankingi i anti-cheat** `P2` · *Zależy od: P2-01*
- [ ] **P2-03 — Warsztat modów i paczki kolejnych sezonów** `P2` · *Zależy od: REL-02, CONTENT-04*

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
