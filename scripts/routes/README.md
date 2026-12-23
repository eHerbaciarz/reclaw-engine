# Trasy ze zbieraniem skarbów

`tests/treasure/*.txt` – przejścia poziomów 2–6 od startu do bossa / kawałka mapy, ze skarbami po drodze.
W nagłówku każdej: ile skarbów ma zebrać (`# expect treasure N of M`).

Sprawdzenie wszystkich (Linux, zwykły build):

    scripts/routes/check_routes.py --game FOLDER_GRY [--only l03] [--window]

Pojedynczo, także na Windows: zmienne `RECLAW_AUTOPLAY=<plik>`, `RECLAW_FAST=1`,
`RECLAW_WINDOW=320x180@0.25`, `RECLAW_PHYSICS=tiles5`. Bez `RECLAW_FAST=1` trasy się rozjeżdżają:
liczba kroków gry przed odsłonięciem poziomu zależy od liczby klatek, więc windy są w innym miejscu.

Stan z 23.12.2026: trasy nagrane na 4c38ecfc. Po zmianach wrogów i pułapek (687f1c7b, c2aebd99) przechodzi
poziom 2 (354 skarby), a 3–6 rozjeżdżają się i czekają na nowe nagranie.

## Nagranie od nowa (po zmianie fizyki)

    cmake -S platform/linux -B build-search -DRECLAW_ROUTE_SEARCH=ON && cmake --build build-search
    scripts/routes/find_route.py --game FOLDER_GRY --exe openclaw --level 2 --end 1037 --out l02.txt

`--end`: warp do bossa (poziom 2: 1037, 4: 108, 6: 1270); na 3 i 5 niepotrzebne. `--resume` – dalej od
ostatniego zapisu, `--only-finish` – od niego prosto do końca poziomu. Zajmuje ok. godziny na poziom albo dłużej.

- `RouteSearch.cpp` – gra jako drzewo procesów (fork): każdy to jeden stan gry, ruch = kopia, która gra klawisze.
- `levelmap.py`, `reach.c` – mapa poziomu i koszt dojścia; tylko podpowiada, co próbować.
- `find_route.py` – wybiera skarb, szuka ruchów w grze, zapisuje klawisze.
