# Trasy ze zbieraniem skarbów

`tests/treasure/*.txt` – przejścia poziomów 1–7 od startu do bossa / kawałka mapy, ze skarbami po drodze (1, 5 i 7: wszystkie).
W nagłówku każdej: ile skarbów ma zebrać (`# expect treasure N of M`).

Sprawdzenie wszystkich (Linux, zwykły build):

    scripts/routes/check_routes.py --game FOLDER_GRY [--only l03] [--window]

Pojedynczo, także na Windows: zmienne `RECLAW_AUTOPLAY=<plik>`, `RECLAW_FAST=1`,
`RECLAW_WINDOW=320x180@0.25`, `RECLAW_PHYSICS=tiles5`. Bez `RECLAW_FAST=1` trasy się rozjeżdżają:
liczba kroków gry przed odsłonięciem poziomu zależy od liczby klatek, więc windy są w innym miejscu.

Stan z 23.12.2026: wszystkie pięć tras przechodzi na cf9ed409. Każda zmiana fizyki, wrogów albo pułapek może je
rozjechać; wtedy trzeba je nagrać od nowa.

## Nagranie od nowa (po zmianie fizyki)

    cmake -S platform/linux -B build-search -DRECLAW_ROUTE_SEARCH=ON && cmake --build build-search
    scripts/routes/find_route.py --game FOLDER_GRY --exe openclaw --level 2 --end 1037 --out l02.txt

`--end`: warp do bossa (poziom 2: 1037, 4: 108, 6: 1270); na 3 i 5 niepotrzebne. `--resume` – dalej od
ostatniego zapisu, `--only-finish` – od niego prosto do końca poziomu. Zajmuje ok. godziny na poziom albo dłużej.

- `RouteSearch.cpp` – gra jako drzewo procesów (fork): każdy to jeden stan gry, ruch = kopia, która gra klawisze.
- `levelmap.py`, `reach.c` – mapa poziomu i koszt dojścia; tylko podpowiada, co próbować.
- `find_route.py` – wybiera skarb, szuka ruchów w grze, zapisuje klawisze.

## Komplet skarbów (poziomy 1 i 7)

Sam automat zbiera ok. 90 %. Reszta to kolejność, którą trzeba mu podpowiedzieć (numery obiektów: `dump.txt` w folderze `--work`):

- `--next 1107,888,0,606` – najpierw te, po kolei; `0` = poczekaj, aż skończy się kocimiętka; `A:B` – B dopiero po A
  (albo po wejściu w teleport A); `-ID` – skrzynia lub wróg; `10000000+ID` – kocimiętka (jeśli po niej jest `kocimiętka:skarb`,
  automat bierze ją tak, żeby zdążyć); `!` na końcu – bez utraty innych.
- `--hold "524:538"` – nie ruszaj 524, dopóki nie ma 538.
- `A:@X/Y` – stań w tym miejscu (Y = podłoga − 56); `~ID` – na siłę, choć mapa nie widzi drogi (rzędy znikających półek);
  `ID+ID+ID` – kilka monet razem, w jednym podejściu; `-MEWA&ID` – droga do ID, powtarzana później i z ciosami, aż mewa spadnie po drodze.
- Cała kolejność dla poziomu 7: `plan_l07.txt` (`--next`, a w ostatnim wierszu `--hold`). „lost N” w wyniku: tyle skarbów ten ruch odciął.
- Co 250 kroków zostaje `OUT.stateN`: skopiowany na `OUT.state` i `--resume` pozwala poprawić samą końcówkę.
