# Źródła i przygotowanie zasobów

**Krokiew DEM.** Wycinek 4608 × 4608 m, raster 289 × 289, krok 16 m, PNG grayscale 16 bitów. Wartość piksela to wysokość w metrach; kolumny rosną na wschód, wiersze na północ. Środek 49,2789°N, 19,9600°E jest przybliżonym punktem rejestracji, a oś skoczni jest przybliżona kierunkiem północnym. Lokalny datum i pas wokół trasy dopasowuje renderer. Jest to wizualizacja otoczenia, nie pomiar geodezyjny progu. Raster dołączono do gry, połączenie sieciowe w czasie rozgrywki jest zbędne. Odtworzenie: `py tools/import_zakopane_terrain.py` (Pillow, NumPy).

Terrain Tiles, Mapzen, pobrano 2026-12-02. Europe terrain data produced using Copernicus data and information funded by the European Union – EU-DEM layers. Global GMTED2010 and SRTM terrain data courtesy of the U.S. Geological Survey. Modyfikacje obejmują zmianę siatki, przycięcie i kwantyzację do metra. [Źródło i warunki użycia](https://registry.opendata.aws/terrain-tiles/) · [atrybucja poszczególnych dostawców](https://github.com/tilezen/joerd/blob/master/docs/attribution.md)

Normalne, ziarno i prążki śniegu, niebo i geometria roślinności zostały opracowane w projekcie. Galeria DSJ4 służy wyłącznie jako odniesienie wizualne.
