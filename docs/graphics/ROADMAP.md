# Epic Graphics Overhaul — roadmapa wdrożenia

Właścicielami prac pozostają wskazane istniejące zadania VK, HILL, PHYS, CONTENT, REPLAY i QA. GFX uszczegóławia ich zakres wizualny. Etap fundamentów obejmuje GFX-01–07, produkcja referencji GFX-08–16, optymalizacja i odbiór GFX-17–19. GFX-20 wymaga osobnego potwierdzenia jakości. Numer nie narzuca kolejności w obrębie etapu.

Każdy wiersz określa dwa podzadania implementacyjne A i B, ich wspólny priorytet, zależności oraz techniczny zakres. DoD każdego podzadania obejmuje kompilację i odpowiednie testy, udokumentowany odbiór wymienionego kryterium oraz przejazd Vulkan z walidacją i ujęciem porównawczym dla zmian obrazu. Cel dla referencji: 1920 × 1080 przy 60 FPS i p95 ≤ 16,67 ms na RX 6950 XT / i7-12700F. Pomiar tej karty nie zastępuje testu na słabszym GPU.

|Grupa|Priorytet / zależności|A|B|Kryterium odbioru|Test|
|---|---|---|---|---|---|
|GFX-01 Audyt|P0 · VK-07,HILL-10,PHYS-06|zinwentaryzować formaty i synchronizację|sprawdzić scenę bazową Release|dwa kadry tej samej lokalizacji i identyfikowalny commit|powtórka ujęć na belce i całej trasy|
|GFX-02 Geometria|P0 · 01|wyeliminować zdegenerowane ściany|wygładzić siatki organiczne i zachować ostre krawędzie konstrukcji|jednostkowe normalne i dodatnie pola trójkątów|kontrola indeksów i odbłysku podczas ruchu|
|GFX-03 Tekstury|P0 · 02,VK-07|wdrożyć teksturę detalu i łańcuch mipów|rozdzielić profile powierzchni oraz tworzenie samplerów według możliwości GPU|stabilny detal z bliska i z daleka bez błędów layoutów|ujęcie wzdłuż torów i walidacja transferu|
|GFX-04 glTF|P0 · 02,03|wczytać glTF i GLB z hierarchią, accessorami i teksturami|obsłużyć skiny, wagi i klipy w procesie eksportu z Blendera|ten sam model w obu kontenerach i zgodne położenie stóp|fixture ze skinem, mapami liniowymi/sRGB i instancją węzła|
|GFX-05 Światło|P0 · 02,03|obliczać słońce i półkulę nieba we fragmencie|ustawić ekspozycję i kierunek w parametrach sceny|śnieg zachowuje szczegóły i czytelność band|porównanie ujęć w słońcu i pod światło|
|GFX-06 Cienie|P1 · 05|mapa depth z perspektywy słońca i sampling PCF|ustabilizować projekcję i bias, sprawdzić potrzebę kaskad|kontakt nart i drzew, brak migotania przy ruchu kamery|przejazd wzdłuż całej trasy z validation sync|
|GFX-07 PBR|P1 · 03,04,05|połączyć base color, roughness i metalness|obsłużyć normal, AO i emissive w odpowiednich przestrzeniach|lód, śnieg, tkanina i metal różnią się reakcją na słońce|scena kontrolna przy dwóch kątach obserwacji|
|GFX-08 Skocznia|P0 · 02,HILL-06,HILL-08|dopasować tory i stanowiska belek do stóp|dopracować schody, bandy i wskaźniki dystansu|profil kontaktu i kalibracja K/HS pozostają identyczne|testy profilu, ruch nart, linia celu po zmianie dystansu|
|GFX-09 Zawodnik|P0 · 04,PHYS-06|zbudować sylwetkę i dwie osobne narty|dodać sprzęt, barwy, numer i parametry wyglądu|czytelny kask, gogle, buty, wiązania i proporcje w metrach|przegląd obracanej sylwetki i ten sam wynik dla różnych strojów|
|GFX-10 Animacja|P1 · 09,PHYS-05,PHYS-06|powiązać kości z orientacją, V i rozkrokiem snapshotu|dodać blend, IK i klipy stanów od belki do celebracji/upadku|brak dryfu stóp i skoków pozy po przejściu stanu|kontakty na progu, lądowanie równoległe, telemark, upadek|
|GFX-11 Teren|P0 · 02,CONTENT-07|połączyć siatkę stoku z obrzeżem trasy|wczytać wysokości i ustalić georeferencję DEM|ciągła ziemia po obu stronach bez przenikania toru|przekroje wokół progu i wybiegu, kamera swobodna|
|GFX-12 Roślinność|P1 · 03,11,HILL-10|zbudować nieregularne korony i rozmieścić las|wprowadzić drzewa liściaste i LOD/billboard ze zgodną sylwetką|brak stożków i drzew w korytarzu skoku|test deterministycznego scatter i ruch między LOD|
|GFX-13 Infrastruktura|P1 · 04,08,11,CONTENT-08|opracować wieżę, schody, barierki i stanowiska|uzupełnić trybuny, siatki, reklamy, drogi i publiczność|czytelna funkcja i skala elementów na ujęciu TV|spacer po otoczeniu i kontrola kolizji z kamerą|
|GFX-14 Atmosfera|P1 · 05,11,CONTENT-04,CONTENT-09|niebo, chmury i zamglenie odległego lasu|powiązać noc, reflektory, lato, opady i wiatr ze stanem pogody|spójna widoczność skoczka w każdym scenariuszu|ten sam replay w dwóch porach dnia i porach roku|
|GFX-15 Kamery|P1 · 08,10,REPLAY-02|dostroić optykę i śledzenie|opracować ujęcia znad skoczni, lądowania i powtórek|zawodnik pozostaje w kadrze, HUD czytelny|pełny skok i przełączanie kamer przy różnych proporcjach okna|
|GFX-16 Wielka Krokiew|P0 · 06–15,CONTENT-11|złożyć zimową lokalizację referencyjną|odebrać belkę, próg, lot, lądowanie i wybieg|komplet ujęć i akceptacja jakości referencji|porównanie z dokumentacją obiektu i ujęciami bazowymi|
|GFX-17 Wydajność|P1 · 03,06,12,CONTENT-05|wprowadzić culling, LOD i grupowanie|zmierzyć koszty CPU/GPU, pamięć i kompresję|1080p 60 FPS z jawnym GPU i budżetem 16,67 ms|p50/p95 ustalonej sekwencji po rozgrzewce|
|GFX-18 Presety|P1 · 17,CONTENT-10|Low/Medium/High/Ultra dla detalu i cieni|zapis i odczyt wyłącznie w warstwie prezentacji|ta sama trajektoria i wynik w każdym ustawieniu|odtworzenie identycznych wejść we wszystkich presetach|
|GFX-19 QA|P0 · 16–18,QA-03,QA-06|zarejestrować ujęcia i pomiary na karcie referencyjnej|sprawdzić resize, smoke i replay w validation layers|zero błędów, porównywalne wyniki i zapisane ograniczenia|CTest headless i Vulkan, długi przejazd Release|
|GFX-20 Pozostałe lokalizacje|P2 · odbiór 16 i 19|wybrać następny homologowany profil i zebrać źródła|przenieść materiały i dopracować odrębne otoczenie|zachowane lokalne proporcje i profil sportowy|protokół odbioru taki jak dla Zakopanego|
