# Audyt grafiki — Wielka Krokiew HS140
Stan wyjściowy: commit `4ce9a38`, scena `data/hills/zakopane.json`, domyślne ziarno, Windows/Vulkan. Zrzuty z działającej wersji Release, obszar klienta 1280 × 720: [zawodnik na belce](docs/graphics/before-gate.jpg), [widok całej skoczni](docs/graphics/before-venue.jpg). Przed zmianami w kodzie wykonano obie fotografie okna gry.

| Obszar | Stan wyjściowy i przyczyna | Priorytet, działanie i zależność |
|---|---|---|
| Forward, depth, pamięć | Dynamic rendering Vulkan 1.3, D32/D16, dwa zestawy zasobów klatek, VMA, transfer do pamięci GPU i Synchronization2 już działają. Instancje grupowane według siatki i materiału. | P0 zachować izolację klatek, testy przebudowy swapchainu i aktualizacji pasów. |
| Wierzchołki i światło | Pozycja, normalna, UV i kolor. Lambert liczony na wierzchołku, wspólny dla lodu i tkaniny. Obiekty dekoracyjne mają płaskie normalne i puste UV. Brak tangentów oraz wzorca ekspozycji. | P0 normalne w przestrzeni świata i światło we fragmencie; ramka styczna oraz mapy w danych liniowych. |
| Materiały i tekstury | Tinty i prostokąty atlasu. Jedno RGBA8 UNORM 2 × 2, nearest, jeden poziom. Skocznia w ogóle go nie próbkuje. Swapchain preferuje sRGB. Brak materiałów glTF, roughness, AO, emisji i normal map. | P0 jawne klasy powierzchni, mipmapy i anizotropia, następnie import tekstur i BRDF. |
| Cienie i krawędzie | Bufor głębokości tylko od strony kamery. Brak przebiegu słońca, PCF i AA. | P1 mapa od strony światła, bias zależny od nachylenia, dopiero potem ocena pokrycia/CSM i AA. |
| Skocznia | Hermite, zmienna szerokość, próbki co ok. 0,5 m i analityczne normalne już działają. K/HS i linia celu mają kalibrację. Wszystkie belki wyrastają ponad ślizg. Rozstaw stalowych pasów różni się od rozstawu nart. | P0 usunąć przeszkody wizualne i dostroić rozstaw. Nie zmieniać splajnu ani kalibracji. |
| Teren | Apron kończy się kilka metrów poza zeskokiem. Wysokość pod drzewa liczona niezależnie od siatki, tło to kolor czyszczenia. | P0 połączyć podłoże z profilem, osobno modelować dalsze stoki; kadrować względem trasy. P1 DEM z udokumentowanym układem odniesienia. |
| Otoczenie | Deterministyczne strefy i wykluczenia działają. Świerk to trzy sześcioboczne stożki, wieża i trybuna to pudełka. Profil Zakopanego posiada własną tożsamość. | P1 korony z gałęzi, warianty i sylwety w oddali. Utrzymać strefy sportowe i budżet instancji. |
| Asset pipeline, zawodnik | fastgltf w zależnościach, brak ścieżki ładowania modeli w scenie. Czternaście instancji sześcianu dla obu nart, głowy i kończyn. | P0 importer i własny model w metrach, oś +X w kierunku progu. P1 skin, materiały i wygląd stroju. |
| Ruch | Macierze segmentów, kąt nart, bank, V i rozkrok telemarku już wynikają z interpolowanego snapshotu. Dwuczłonowe nogi korygują krok. Brak klipów, wag i mieszania quaternions. | P1 zachować podparcie stóp, dodać rig i animacje nad stanami fizyki. |
| Kamery i atmosfera | Boczne śledzenie, pogoń, belka, trzy stanowiska TV i kamera swobodna. Wspólne pionowe FOV 60°, nagłe przejścia TV. Brak systemu światła stadionowego, nieba i chmur. Wiatr istnieje w symulacji. | P1 ciaśniejsza optyka sportowa, niebo i mgła w jednej palecie; pogoda zależy od CONTENT-09, powtórki od REPLAY. |
| Skalowanie | Jeden poziom jakości. Brak odrzucania poza kamerą, przełączania LOD, GPU timestamps i benchmarku percentyli. | P1 porównywalny pomiar 1080p i presety niezależne od fizyki. |
 
### Wzorce wizualne i licencje

W materiałach DSJ4 skala zawodnika, czytelny profil najazdu, horyzont i zalesione otoczenie pozwalają ocenić ruch bez wskaźników ekranowych. Przy odbiorze ujęć porównujemy te relacje, czytelność V i podparcie nart. Do Zakopanego punktem odniesienia są K125/HS140, położenie trybun przy wybiegu i stok porośnięty lasem. Lokalny profil ma udokumentowaną dokładność przybliżoną. [Mediamond](https://www.mediamond.fi/dsj4/) · [Galeria DSJ4](https://www.mediamond.fi/dsj4/gallery/) · [DSJ24](https://dsj24.pl/) · [Archiwum skoczni](https://www.skisprungschanzen.com/) · [Rekonstrukcja profilu](docs/hills/zakopane.md)

Dla renderera punktami odniesienia są opis mipmap, przestrzeni barw i synchronizacji w dokumentacji Vulkan, przykłady cieni Willemsa i konwencje materiałów, skór i animacji Khronos. RenderDoc służy do inspekcji przebiegów. Poly Haven i ambientCG są potencjalnymi źródłami CC0. Samo odwołanie do katalogu nie oznacza użycia zasobu w grze. [Vulkan Tutorial](https://docs.vulkan.org/tutorial/latest/) · [Sascha Willems](https://github.com/SaschaWillems/Vulkan) · [glTF](https://www.khronos.org/gltf/) · [RenderDoc](https://renderdoc.org/) · [Poly Haven](https://polyhaven.com/) · [ambientCG](https://ambientcg.com/)

[Etapy i kryteria odbioru](docs/graphics/ROADMAP.md)
