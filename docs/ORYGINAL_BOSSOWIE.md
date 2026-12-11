# Bossowie – porównanie z oryginałem (CLAW.EXE + CrazyHook)

Pomiary: oryginał pod Wine (`scripts/original`), te same ruchy Clawa co testy
`tests/physics/16-23` i `tests/bossintro`. ReClaw: build bez Box2D (`tiles5`).

## Wstęp (BossStager, CLAW.EXE 0x4913d0) – przeniesiony (808f6069)

Stany 0x1f43–0x1f48, potem tytuł 0x1f40–0x1f44; flaga walki `[0x53b0f8]`:
1 = wstęp, 2 = walka (Claw i większość bossów działa dopiero przy 2).

| krok | oryginał |
|---|---|
| dotknięcie stagera (0x1f43) | pasek zdrowia bossa, kamera do bossa (jego X, Y), 950 ms |
| 0x1f46 | kwestia bossa (`LEVEL_STAGING_ENEMY`), długość + 100 ms |
| 0x1f48 | kamera do Clawa, 850 ms |
| 0x1f45 | kwestia Clawa (`LEVEL_STAGING_CLAW`), długość + 100 ms |
| 0x1f47 | 200 ms |
| 0x1f40/41 | tytuł `LEVEL_BOSSNAME` z 220 px nad ekranem do 160 px, 200·dt/1000 px na klatkę (całe piksele: 3 px, 180 px/s) |
| lądowanie | wstrząs 750 ms, `GAME_SDPT2` + `LEVEL_DEFEAT`, 1,5 s |
| 0x1f42 | w prawo 600·dt/1000 px na klatkę do 1,5 szerokości ekranu (640 px od środka) |
| 0x1f44 | flaga = 2: walka, Claw może się ruszać |

Bossowie w czasie wstępu (pomiar): LaRaux gra IDLE.ANI (3 s stania + zaczepka)
i rusza 4,4–7,8 s po wylądowaniu Clawa; Katherine ~1,5 s; Wolvington ~0,3 s;
pozostali dopiero przy fladze 2.

## LaRaux (L2)

Klasa C++ (new 0x4a0, konstruktor 0x480cb0, vtable 0x510be8) na wspólnej klasie
przeciwnika (konstruktor 0x40e5c0) – większość zachowania (chód, ciosy, odskok)
jest w klasie bazowej, LaRaux nadpisuje 4 metody (0x481210, 0x481600, 0x481810,
0x481920) i ustawia parametry: życie 100, obrażenia 5, pary (zasięg, szansa)
(500, 20), (300, 20), (150, 20), (100, 20), szansa bloku `[0x30c]` = 100.
0x481600: przy ciosie losuje dźwięk (`LEVEL_STAB`/`STAB2`/`STAB3`) i, gdy Claw
atakuje, blokuje zależnie od odległości `[0x3ec]`: <100, 100–200, 200–500 px.

Pomiar, 3 walki po 40 s (te same ruchy Clawa):

| | oryginał | ReClaw (11.12) |
|---|---|---|
| ciosy | 32–46 % czasu | 36 % |
| chód | 25–38 % | 50 % |
| odskok w tył | 1–4 razy | 1 raz |
| trafienia LaRaux | 0–6 (100 → 65 najwyżej) | ok. 10 (100 → 50) |
| trafienia Clawa | 14–17 | ok. 10 |

Wniosek: LaRaux w ReClaw jest wyraźnie łatwiejszy niż w oryginale.

## Wspólna klasa przeciwnika (CLAW.EXE) – odczytane 11.12

Jak to działa:
- Logika obiektu (np. `Raux` 0x480b40) tworzy przy stanie 0 obiekt C++ (LaRaux:
  `new 0x4a0`, konstruktor 0x480cb0, vtable 0x510be8, klasa bazowa 0x40e5c0) i
  potem co klatkę woła 0x4def40: najpierw `vt[3]` (przygotowanie klatki), potem
  `vt[4]` z numerem stanu z `[ObjectV+0x1c]` – stan obsługuje metoda z mapy
  stanów (mapa klasy, np. LaRaux 0x53a888, a gdy jej nie ma – mapa bazowa
  0x5acd30). Mapy wypełniane są przy starcie gry; wtyczka `RecLog.lua` zrzuca je
  do logu, a numer stanu (`vs=`) loguje co klatkę.
- Nazwy stanów (mapa bazowa, z pamięci gry): 2000 LS_IDLE, 2001 LS_FALLING,
  2003 LS_STRIKE, 2005 LS_JUMP, 2011 LS_PAUSE, 2013 LS_MOVEBACK, 2014 LS_MOVEAHEAD,
  2015/2016 LS_BLOCKHIGH/LOW, 2018 LS_HOME (decyzja, 1 klatka), 2019 LS_JUMPATCLAW,
  2020 LS_JUMPBACK, 2021 LS_ADVANCE, 2022 LS_FASTADVANCE, 2023 LS_PACING,
  2024/2025 LS_HITLOW/HIGH, 2029 LS_JUMPOVER, … (do 2118; 2039 LS_GABRIELATTACK,
  2044 LS_SLIDEATTACK, 2053 LS_MAGICATTACK – inni bossowie).
- Strefa Clawa `[obj+0x1ac]` (0x43f480, co klatkę): prostokąty wokół przeciwnika z
  parametrów (zasięg, wysokość): LaRaux 4 = Claw bliżej niż ~100 px, 3 = 100–150,
  2 = 150–300, 1/0 = dalej (lub poza wysokością), 5/6 – specjalne. `[obj+0x1b4]` =
  2 Claw z prawej, 3 z lewej.
- Bazowe LS_HOME (0x44f210, r = rand() % 421): strefa 0/1 → LS_FASTADVANCE,
  2 → LS_ADVANCE, 3/4 → cios gdy r < `[0x30c]` (LaRaux 100: 24 %), inaczej
  LS_PAUSE 300–600 ms; 5/6 → 0x4505a0.
- Akcje (vtable): 0x74 LS_STRIKE, 0x7c LS_JUMP, 0x80 LS_MOVEBACK, 0x84 LS_MOVEAHEAD,
  0x64/0x60 ruch, 0xac pauza.

LaRaux nadpisuje:
- LS_HOME (0x481a60, r = rand() % 121): strefa 2 → przy r < 20 skok nad Clawem
  (LS_JUMPOVER, 0x481ba0, gdy Claw na ziemi), inaczej bazowe (LS_ADVANCE);
  strefa 3 → r < 100 cios, r < 120 krok naprzód, inaczej bazowe; strefa 4 →
  pół na pół krok w tył / cios; inne strefy → bazowe.
- przygotowanie klatki (0x481600): przy ciosie losuje dźwięk (STAB/STAB2/STAB3 +
  BLOCK1/2); gdy Claw atakuje z bliska (strefa 3/4, w stronę LaRaux), co klatkę
  losuje 0–999: < 100 LS_JUMPBACK, 100–200 LS_JUMP, 200–500 LS_JUMPOVER.
- LS_IDLE (0x4819c0), LS_HITLOW/HIGH (0x481ec0), 0x481810 (blok 1 na 10 ciosów).

Zmierzone stany LaRaux (walka 40 s): LS_STRIKE 400 ms, LS_ADVANCE 58 px/s,
LS_FASTADVANCE 112 px/s, LS_MOVEAHEAD/MOVEBACK 145 px/s przez 250–780 ms,
LS_JUMPOVER 270–400 ms, 320–440 px/s, 32 px w górę, LS_PAUSE 500 ms.
W ReClaw: chód 127 px/s zawsze, cios zawsze gdy Claw w czujniku, kroki i skoki
sprawdzane co 500 ms – stąd więcej chodzenia, mniej ciosów i więcej trafień.

## LaRaux w ReClaw (93b9e6a6)

`RauxMovesAIStateComponent`: LS_HOME po każdej akcji (wyżej), LS_ADVANCE / LS_FASTADVANCE
idą, dopóki Claw jest dalej niż 150 px (LS_FASTADVANCE przechodzi w LS_ADVANCE przy 300 px,
LS_ADVANCE w szybki przy 500 px). Ta sama walka co w oryginale: ciosy 41 % czasu, trafiony
0 razy; Claw trafiony 7 razy (oryginał 14–17 – do sprawdzenia: zasięg ciosu / pozycje).
Dodane (215c6134): reakcja na cios Clawa (0x481600; zegar 100 ms gry 0x53fa20, `[0x3ec]` =
rand % 1000 tylko w klatce zegara: < 100 LS_JUMPBACK – 100 px od Clawa, < 200 LS_JUMP –
600 px/s w górę, < 500 LS_JUMPOVER), LS_IDLE na końcu zasięgu (0x481920 / 0x4819c0: Claw
w 150 px – od razu LS_HOME, inaczej po 4 s 5 % na tik), po LS_HITLOW/HIGH od razu cios
(0x481ec0). 5 walk: ciosy 34–46 %, LaRaux trafiony 0–4, Claw trafiony 2–8 (oryginał 14–17).
Oryginał trafia Clawa często z bardzo bliska (0–70 px, serie ciosów) i w czasie przeskoku
(klatki 804/806) – w ReClaw przeskok nie rani; do sprawdzenia także czas nietykalności
Clawa po trafieniu (oryginał: odstępy co najmniej 850 ms, ReClaw 500 ms).

## Strefy i trafienia (160eed51)

- Strefy (0x43f480) to prostokąty wokół LaRaux: połowa szerokości 100 / 150 / 300 / 300 / 500
  dla stref 4 / 3 / 2 / 1 / 0 (`[0x2d4]`, `[0x2cc]`, `[0x2c4]`, `[0x2bc]`, `[0x2b4]`), połowa
  wysokości 20 (strefa 1: 40), obcięte do jego terenu (23629–24052) ± 150 px. Claw poza
  wszystkimi przez 500 ms: strefa 5 (LS_FASTADVANCE / LS_HOME → LS_IDLE, czeka na lądowanie).
  Skok Clawa wyżej niż 20 px wyrzuca go ze stref 2–4 – stąd w oryginale LaRaux podbiega pod
  skaczącego Clawa i tnie z bliska.
- LS_MOVEAHEAD (0x440a70): cel = X Clawa ± (40 + rand % 41); LS_MOVEBACK (0x4407a0): X + 75 +
  rand % 51 od Clawa; cel poza terenem → krok nie startuje, LS_HOME idzie dalej (0x44f210
  sprawdza nazwę stanu i nic nie robi, gdy akcja już go zmieniła).
- Trafiony Claw: 3 px na 1/60 s (180 px/s) od napastnika przez 150 ms (~27 px), przy ścianie
  mniej; klatki 20/22 przez ~350 ms.
- Przeskok (LS_JUMPOVER, klatki 804–806) rani Clawa, gdy LaRaux spada ~30 px od niego.
- `[0x30c]` (szansa ciosu) = 100 – potwierdzone.
- 5 walk: Claw trafiony 6–10 (oryginał 14–17), ciosy z 3–150 px (oryginał większość < 100).
  Zostało: oryginał tnie ~35 razy na walkę, ReClaw 13–16; nietykalność Clawa po trafieniu
  (oryginał ≥ 850 ms, ReClaw 500 ms).

## Uczciwe porównanie (edc05350)

- Test 16 włącza Clawowi nietykalność na 30 s (`cmd invulnerable`), a oryginał biegał z
  `-GOD` (obrywa, ale nie ginie) – stąd wcześniejsze „Claw trafiony 2–10”. Nowy test
  `tests/bossfight/l2.txt` (bez nietykalności): Claw trafiony 10–19 razy w 5 walkach
  (oryginał 14–17), LaRaux trafiony 0–3 (oryginał 0–6).
- Cios LaRaux rani w klatce 304 (ostatniej), 283 ms po początku (33+50+100+100 ms) –
  zmierzone na 18 trafieniach; w ReClaw było w klatce 303.
- Zasięg ciosu w oryginale: trafia Clawa 13–135 px od LaRaux (~50 % ciosów w tym zakresie,
  reszta trafia w nietykalnego lub skaczącego Clawa), nigdy od 140 px.
- W oryginale dotknięcie LaRaux nie rani (wszystkie trafienia po 5). W ReClaw wrogowie
  mają „aurę” (BASE_ENEMY: 10 co 2 s w walce) – dla LaRaux wyłączona; do sprawdzenia, czy
  zwykli wrogowie w oryginale ranią dotykiem.
- Nietykalność Clawa po trafieniu: odstępy w oryginale ≥ 850 ms to co drugi cios LaRaux
  (cios ~420 ms), więc 500 ms w ReClaw daje ten sam rytm.

## Dotyk wrogów (11102b67)

- `tests/touch/l1.txt` (oficer z poziomu 1, Claw wchodzi w niego bez ciosów) w CLAW.EXE: Claw
  stoi w oficerze 3 razy (0,2–0,5 s, także między jego ciosami, nie będąc nietykalnym) – bez
  obrażeń; oba trafienia to cios (klatki 203/204, 10 życia). W walkach z LaRaux (ta sama klasa
  bazowa) wszystkie 63 trafienia to ciosy po 5.
- W ReClaw BASE_ENEMY miał „aurę” 10 co 2 s w walce – wyłączona dla wszystkich ludzi; szczury,
  mewa, ryba zostają z aurą, póki ich nie sprawdzę (ich atak może być właśnie dotykiem).
- Przy okazji: oficer ReClaw tnie częściej niż w oryginale (w tym samym teście 7 trafień vs 2;
  stojąc obok 9 vs 5) – oryginał po ciosie spaceruje (LS_PACING, ~3 s). Do przeniesienia
  razem z klasą bazową przeciwnika.

## Do zrobienia

- Klasa bazowa przeciwnika z CLAW.EXE (stany jako wskaźniki na metody w `[obj+4]`,
  mapa stanów 0x53a888): chód, decyzja o ciosie / bloku / odskoku – wspólna dla
  LaRaux, Katherine, Wolvingtona i zwykłych przeciwników.
- Katherine: w ReClaw stoi i bije w miejscu; w oryginale chodzi tam i z powrotem.
- Pozostali bossowie: pomiary jak dla LaRaux.
- Wstęp w ReClaw kończy się 0,2–0,3 s wcześniej niż w oryginale – do znalezienia.
