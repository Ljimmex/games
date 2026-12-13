<img src="data/assets/nordleap-logo.png" alt="NordLeap" width="240">

# NordLeap

Niezależny symulator skoków narciarskich w **C++20** i **Vulkan 1.3+** dla Windows i Linux.

- [Dokumentacja projektu](01_Skoki_narciarskie_Dokumentacja_projektu%20(2).pdf)
- [Roadmap produkcji](02_Skoki_narciarskie_Roadmap.pdf)
- [Backlog produkcyjny](BACKLOG.md)

## Architektura modułów

```text
app/                 # start, menu, orkiestracja
engine/platform/     # SDL3, okno, wejście, audio (miniaudio)
engine/render/       # Vulkan 1.3 (Vulkan-Hpp, VMA), shadery, renderer 2D/UI
engine/scene/        # kamera, transformacje, siatki
sim/hill/            # profil skoczni, dystans, kolizje (brak zależności od Vulkan/SDL)
sim/physics/         # najazd, lot, lądowanie (fixed timestep 120 Hz)
sim/competition/     # punktacja, zasady FIS, jury, formaty zawodów
sim/career/          # AI, kalendarze, rankingi, zapis
data/                # wersjonowane JSON, modele, schematy SQL
tools/               # hill editor, walidatory
tests/               # testy jednostkowe i integracyjne (Catch2, headless)
```

> **Zasada izolacji:** biblioteka `ski_sim` (`sim/*`) nie linkuje Vulkan ani SDL, dzięki czemu całą symulację, punktację i konkursy AI można uruchamiać i testować headless.

## Wymagania narzędziowe

- Kompilator **C++20** (MSVC 2022+, Clang 16+ lub GCC 12+)
- **CMake** 3.25+ oraz **Ninja**
- **vcpkg** (`VCPKG_ROOT` ustawione w środowisku) — tryb manifestowy (`vcpkg.json`) z zablokowanymi wersjami zależności
- **Vulkan SDK** 1.3+ (dla pełnego builda z silnikiem 3D; testy `ski_sim` działają bez GPU i bez Vulkan SDK)

### Szybka instalacja narzędzi na Windows (PowerShell)

```powershell
winget install Kitware.CMake Ninja-build.Ninja KhronosGroup.VulkanSDK
winget install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

Przed budowaniem przez `Ninja` na Windows załaduj środowisko MSVC (w tym samym katalogu):
```powershell
& "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
```

Dla **vcpkg**:
```powershell
git clone https://github.com/microsoft/vcpkg.git C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat
setx VCPKG_ROOT C:\vcpkg
```

## Budowanie i testy

### 1. Tryb pełny (silnik + symulacja, przez vcpkg + CMakePresets)

```bash
cmake --preset windows-debug   # lub linux-debug
cmake --build --preset windows-debug
ctest --preset windows-debug --output-on-failure
```

### 2. Tryb headless (`ski_sim` + testy bez GPU, Vulkan i SDL)

```bash
cmake --preset headless-debug
cmake --build --preset headless-debug
ctest --preset headless-debug --output-on-failure
```

### 3. Stress test resize/minimalizacji (VK-02, dowód DoD)

```powershell
$env:SKI_VK02_STRESS = "1"
.\build\windows-debug\app\skoki_app.exe   # 100 cykli resize + minimize/restore
```

Oczekiwany wynik: `[VK02] STRESS OK: 100 resize/minimize cycles, 0 validation errors`.

### 4. Smoke test czyszczenia koloru (VK-03, dowód DoD)

```powershell
$env:SKI_VK03_FRAMES = "120"
.\build\windows-debug\app\skoki_app.exe   # 120 klatek: dynamicRendering + synchronization2
```

Oczekiwany wynik: `[VK03] FRAMES OK: 120 frames cleared, 0 validation errors`.

### SCN-01 — kamera swobodna

WASD porusza kamerą z prędkością 20 m/s, spacja unosi ją, a lewy Ctrl obniża. Przytrzymaj prawy przycisk myszy, żeby się rozglądać. Esc zamyka aplikację.

### HILL-03 — widok skoczni

Uruchom `skoki_app`, aby zobaczyć fikcyjną skocznię K60 w stylistyce Zakopanego, z kamerą ustawioną z boku i z góry. Aby wczytać inny profil, podaj ścieżkę do JSON jako pierwszy argument, np. `skoki_app data/hills/training_hill.json` z katalogu projektu. Zmiana profilu wymaga ponownego uruchomienia aplikacji. Ostatni odcinek między węzłami najazdu wyznacza stół progu. Dla najazdu opisanego tylko dwoma węzłami próg zajmuje ostatni krok siatki.

### HILL-05 — oznaczenia i kamery

Aplikacja startuje z kamery bocznej. **C** przełącza ją na kamerę swobodną i z powrotem. Czerwony pas z tablicą **K** i niebieski z tablicą **HS** odpowiadają odległościom z kalibracji profilu. Krótkie kreski oznaczają kolejne 5 m. *Fall line* jest przerywanym rzędem ciemnozielonych krzaków; na fikcyjnej skoczni znajduje się demonstracyjnie w 65% długości poziomej wybiegu, a w Zakopanem na początku zeskoku. Belki są ustawione według odległości po łuku najazdu.

Domyślne ziarno otoczenia to `2027`. Aby zmienić rozmieszczenie i wysokość drzew, ustaw zmienną środowiskową `SKI_SCENE_SEED` na liczbę całkowitą z zakresu 0–4294967295.

![Widok skoczni K60 z kamery bocznej, ziarno 2027](docs/images/hill-05.png)

### HILL-06 — Wielka Krokiew, Zakopane (K125 / HS140)

Po zbudowaniu wersji Windows Debug uruchom z katalogu projektu:

```powershell
.\build\windows-debug\app\skoki_app.exe .\build\windows-debug\app\hills\zakopane.json
```

Geometria sportowa korzysta z dostarczonego opisu DSJ4 `Zakopane-HS140-POL-3666-v14.xml`: najazd 92,42 m, 34 belki co 0,54 m w poziomie, zeskok P105/K125/HS140 i wybieg wznoszący się o 7 m. Certyfikat FIS 105/POL nadal określa oficjalną tożsamość obiektu i współczynniki konkursu, a tytuł okna zaznacza przybliżoną rekonstrukcję. [Profil, źródła i różnice](docs/hills/zakopane.md).

### HILL-07 — odwrotna mapa odległości

`HillProfile::cross_section_at_distance()` przelicza metry sportowe na współrzędne `x/y`, normalną i szerokość przekroju zeskoku lub wybiegu. Wynik zawiera jawny status dla braku kalibracji oraz celu przed zeskokiem lub za wybiegiem. Pasy K/HS i pomiar kontaktu korzystają z tej samej kalibracji. Kontrakt API, przykład użycia i zakres testów opisuje [dokumentacja odwrotnej mapy odległości](docs/hills/distance-mapping.md).

### HILL-08 — wspólna warstwa linii i dynamiczny cel

`HillLineManager` i `HillLineRenderer` obsługują znaczniki pomiarowe, kreski co 5 m, K, HS, fall line oraz ruchomy cel przez wspólne deskryptory metryczne. Pokrywające się linie zachowują czytelne kolory bez wyłączania depth testu, a cel poza zakresem pokazuje znak ostrzegawczy zamiast nieprawdziwego paska. Zmienną `SKI_HILL08_TARGET` można ustawić na odległość w metrach, a `SKI_HILL08_CAMERA=free` wybrać kamerę swobodną przy starcie. [Angielska dokumentacja zawiera API, scenariusz stresowy i zrzuty obu kamer](docs/hills/line-layer.md).

### HILL-09 — profile otoczenia i rejestr prefabów

Opcjonalne pole `environmentProfile` wskazuje osobny JSON z seedem i zarejestrowanymi prefabami otoczenia. Wczytywanie sprawdza zgodność `hillId`, wersję, rewizję, jednostki, zakres seeda oraz identyfikatory rejestru. K30 działa bez profilu, a K60 używa proceduralnego wariantu Zakopanego. Profil wpływa wyłącznie na wygląd: geometria sportowa, pomiar, homologacja i metadane rekordów pozostają niezależne. [Angielska dokumentacja formatu i migracji](docs/hills/environment-profiles.md).

### HILL-10 — teren, strefy i wykluczenia

Cztery deterministyczne strefy rozmieszczają drzewa poza korytarzem sportowym, najazdem, pasem kamery oraz obrysami wieży i trybun. Każda strefa ma własny strumień losowy oparty na stabilnym ID, dlatego dodanie strefy nie zmienia istniejącego układu. Kontrola obejmuje pełny obrys korony, wysokość i nachylenie podłoża, bez modyfikowania kolizji lub siatki sportowej. [Angielska dokumentacja zawiera algorytm, testy hashy i zrzuty obu kamer](docs/hills/environment-zones.md).

### PHYS-01 — rdzeń symulacji skoku 120 Hz

`JumpSimulation` działa headless bez SDL i Vulkana. Zapewnia maszynę stanów od `OnGate` do `Finished`, warianty `Fall` i `Cancelled`, zdarzenia wejścia/wyjścia, niezmienne snapshoty, interpolację oraz rejestr inputu na każdy tick. Akumulator ogranicza czas klatki do 0,25 s. Dostępny jest także `ski_jump_cli` w buildzie pełnym i headless; 30/60/144 FPS dają identyczny wynik. [Angielska dokumentacja API, kinematyka przejściowa i instrukcja CLI](docs/physics/jump-simulation.md).

### PHYS-02 — najazd i pomiar prędkości na progu

Aby wykonać skok z belki 14 w Zakopanem, uruchom z katalogu projektu poniższe polecenie. W ostatnim wierszu `lip_speed_kmh` podaje prędkość na progu. Ostatni argument wybiera belkę (1–34 na Wielkiej Krokwi).

```powershell
.\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\zakopane.json 60 24 14
```


### PHYS-03 — wybicie i sylwetka skoczka

Z katalogu projektu uruchom tryb łatwy na Wielkiej Krokwi.

```powershell
.\build\windows-debug\app\skoki_app.exe .\data\hills\zakopane.json --easy
```

Spacja zwalnia belkę. Puść ją i naciśnij ponownie przed krawędzią progu, aby się wybić. W trybie łatwym zielone narty i komunikat w tytule okna wskazują okno wybicia. Parametr `--hard` ukrywa te podpowiedzi. R rozpoczyna kolejną próbę, C przełącza kamerę. [Opis impulsu, animacji i porównanie odległości](docs/physics/jump-simulation.md#timing-the-takeoff-phys-03).

### PHYS-04 — lot aerodynamiczny

W locie ruch myszy i **W/S** zmieniają pochylenie ciała, a **A/D** przechyla skoczka na boki. Każda narta niezależnie reaguje na balans i wiatr. Otwarcie V i zmiany kątów mają bezwładność. **Q/E** zwęża lub poszerza układ V. W konsoli ostatni argument określa wiatr w m/s. Wartość dodatnia oznacza wiatr pod narty, ujemna wiatr w plecy.

```powershell
.\build\headless-debug\tools\ski_jump_cli.exe .\data\hills\zakopane.json 120 18 14 ideal 3
```

[Model sił, jednostki i porównanie trzech skoków](docs/physics/jump-simulation.md#aerodynamic-flight-phys-04).

### PHYS-05 — lądowanie i wybieg

Przygotuj telemark jednym przyciskiem myszy, klawiszem **T** lub wschodnim przyciskiem pada. Oba przyciski myszy wybierają lądowanie obunóż. Zacznij **co najmniej 80 ms przed kontaktem** ze śniegiem. Przy szerokim V daj nartom więcej czasu na zamknięcie. Zbyt wczesne wyprostowanie zwiększa opór i może skrócić skok.

Skoczek dostosowuje pozycję do przewidywanego nachylenia zeskoku i prędkości uderzenia. O powodzeniu decydują też ustawienie obu nart, wysunięcie stopy i zapas ugięcia nóg. Symulacja sprawdza dziób, środek, okolice wiązania i tył obu nart. Przy pierwszym kontakcie mierzy odległość od środka między wiązaniami i zaokrągla wynik w dół do 0,5 m. [Kryteria i przykład skoku](docs/physics/jump-simulation.md#landing-and-outrun-phys-05).

### PHYS-06 — sterowanie myszą, kamery i wykresy

| Podczas skoku | Sterowanie |
|---|---|
| Zmiana belki | Na starcie **`,`** obniża belkę, a **`.`** podnosi ją. Numer belki jest widoczny w tytule okna. |
| Start z belki | Kliknij jeden przycisk lub oba razem. Puść przyciski przed wybiciem. |
| Wybicie | LPM + PPM daje pełne wybicie z obu nart. Sam LPM wybija z lewej narty i kieruje skoczka w lewo, sam PPM z prawej i kieruje w prawo. Wybicie z jednej narty daje 70% impulsu przy tym samym timingu. |
| Sylwetka w locie | Ruch myszy w górę (od siebie) pochyla tułów i nogi ku nartom. Ruch w dół (do siebie) prostuje skoczka. W/S koryguje pochylenie, A/D balans. |
| Lądowanie | Kliknij LPM lub PPM przed kontaktem, aby wybrać nogę do telemarku. Wciśnij oba jednocześnie, aby lądować obunóż. |
| Kamery | **1** boczna, **2** śledząca, **3** z belki, **4** TV, **5** swobodna. **C** przełącza kolejno. W kamerze swobodnej mysz steruje widokiem, a Spacja i T obsługują skok. |
| Analiza i powtórzenie | **F3** pokazuje wykresy prędkości, wysokości nad profilem, kąta natarcia lewej i prawej narty oraz łącznej siły nośnej i oporu. **R** ustawia skoczka na belce i czyści wykresy. |
| Następny skok | Po `Finished` lub `Fall` kliknij **LPM/PPM**, naciśnij **Spację** albo **R**. Nowa próba zaczyna się z czystym inputem na belce. |

Skoczek to jeden animowany model GLB z kościami (`data/models/jumper.glb`) zamiast klockowatych segmentów: kombinezon, wiązania, buty, rękawice oraz kask z goglami, z zachowaną długością nart i telemarkiem. Start na Wielkiej Krokwi odbywa się z belki 13 na tarasie schodkowym z numerami, ceramicznymi rowkami i zielonymi panelami; belka jest za sylwetką, a krawędź najazdu i elementy tarasu nie wystają ponad tor. Zobacz [zawodnika przy belce](docs/graphics/final-gate.jpg), [postawę w locie](docs/graphics/final-flight.jpg) i [całą skocznię](docs/graphics/final-venue.jpg).

Przy bardzo wczesnym odbiciu skoczek odrywa się od torów w miejscu naciśnięcia. Ponowny kontakt z rozbiegiem oznacza upadek. W ostatnich 240 ms przed progiem naciśnięcie rozpoczyna wyprost do wybicia na krawędzi. W trybie łatwym po zakończeniu próby zobaczysz, o ile przyspieszyć lub opóźnić następne wybicie. [Opis symulacji i telemetrii](docs/physics/jump-simulation.md#jump-controls-cameras-and-telemetry-phys-06).

### ANIM-07 — pogoda, trudność, AI i powtórki

Pierwsze polecenie uruchamia skok AI w Zakopanem. Po zatrzymaniu zawodnika zamknij okno i uruchom drugie polecenie, aby obejrzeć nagranie. Pomiń `--ai`, aby samodzielnie sterować skoczkiem.

```powershell
$game = '.\build\windows-release\app\skoki_app.exe'
& $game data/hills/zakopane.json --mode simulation --ai --seed 42 --gust 1.5 --turbulence 0.4 --record build/skok.cbor --debug-graphs
& $game data/hills/zakopane.json --replay build/skok.cbor
```

| Tryb | Pomoc w locie |
|---|---|
| `--mode arcade` lub `--easy` | Podpowiedź wybicia, stabilizacja, przymykanie V i próba lądowania obunóż, jeśli gracz nie wybrał pozy |
| `--mode simulation` | Lekka korekta balansu i czułości pochylenia, ręczne lądowanie |
| `--mode hardcore` lub `--hard` | Pełna kontrola bez automatycznych korekt i podpowiedzi |

Wiatr bazowy pod narty ustawisz przez `--headwind`, podmuchy przez `--gust`, a turbulencję przez `--turbulence`. Wszystkie trzy wartości podajesz w m/s. Domyślnie wynoszą zero. **F3** pokazuje wiatr lokalny, średnią z czujników i szacowaną rekompensatę punktową. Parametry AI `--skill` i `--pressure` przyjmują wartości od 0 do 1.

Każda ukończona próba z `--record` zastępuje poprzedni zapis we wskazanym pliku. Podczas powtórki **R** odtwarza skok od początku, a **1–5** zmienia kamerę. [Szczegóły modelu i testów](docs/physics/procedural-animation.md#anim-07--pogoda-trudność-ai-i-powtórki).

### ANIM-08 — debug HUD i walidacja

**F3** pokazuje pełną telemetrię pozy, przepływu, momentów i kontaktu. `--physics data/physics/standard.json` wybiera wersjonowany profil, **F5** go przeładowuje, a **F6** przywraca ustawienia wbudowane. Pełna macierz trzech typów skoczni i czterech FPS, z kontrolą powtórek, Vulkan i VMA:

```powershell
powershell -ExecutionPolicy Bypass -File tools/validate_animation.ps1 -Capture
```

[Wynik końcowej walidacji i hashe CBOR](docs/physics/procedural-animation.md#anim-08--debug-hud-konfiguracja-i-końcowa-walidacja).

### VK-06 — test aktualizacji pasów

Z katalogu projektu uruchom poniższe polecenia w PowerShellu. Test zmienia kolor jednego pasa w każdej klatce i sprawdza liczbę aktualizacji po wypełnieniu obu slotów. Dla K60 oczekiwany wynik to `terrain_uploads=1` i `marking_uploads=158` (40 pasów przy inicjalizacji obu slotów i 118 pojedynczych aktualizacji).

```powershell
$env:SKI_VK03_FRAMES = '120'
$env:SKI_VK06_STRESS = '1'
.\build\windows-debug\app\skoki_app.exe
Remove-Item Env:SKI_VK06_STRESS, Env:SKI_VK03_FRAMES
```

### VK-07 — instancje drzew i atlas materiałów

W zwykłej scenie drzewa dzielą jedną siatkę i atlas z czterema wariantami koloru. Aby porównać koszt rysowania przy stałym materiale, uruchom dwie próby w PowerShellu:

```powershell
$env:SKI_VK03_FRAMES = '120'
foreach ($count in 1, 1000) {
    $env:SKI_VK07_INSTANCES = "$count"
    .\build\windows-debug\app\skoki_app.exe
}
$env:SKI_VK07_RELOAD = '1'
.\build\windows-debug\app\skoki_app.exe
Remove-Item Env:SKI_VK03_FRAMES, Env:SKI_VK07_INSTANCES, Env:SKI_VK07_RELOAD
```

Dla domyślnej skoczni obie pierwsze próby raportują `draw_calls=22`. Ostatnia próba ładuje skocznię treningową, wymienia scenę i cyklicznie rysuje 0, 1 i 1000 instancji. Przy zwalnianiu każdej sceny oczekiwany wynik to `[VMA] live allocations at shutdown=0`.
