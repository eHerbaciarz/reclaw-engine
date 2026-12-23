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

## Oficer z poziomu 1 (20b1c0cc)

Logika `Officer` (0x464850) tworzy obiekt 0x498 (konstruktor 0x4649c0, vtable 0x510440) na
wspólnej klasie wroga 0x44d900 (vtable 0x50f9d4). Nadpisuje: przygotowanie klatki 0x4653e0
(cios niski `LEVEL_OFFICER_STRIKE1` i prostokąt [0x268], gdy Claw kuca, inaczej wysoki
[0x258]), skraj terenu 0x465600, 0x4657e0 (połowa przypadków własny dźwięk) i własną mapę
stanów 0x5362f0: LS_HOME 0x465510, LS_IDLE 0x4656c0.

- Strefy: wszystkie prostokąty 100 px w bok i 40 w górę/dół (`[0x2b4..0x2d8]`), obcięte do
  terenu ± 100 (`[0x2cc]`); teren to MinX/MaxX z poziomu (982–1280 dla oficera przy starcie).
- LS_HOME: twarzą do Clawa; Claw w strefie 0–4 → cios (1/3 z okrzykiem 00340024), inaczej
  LS_PACING (0x4505a0: w prawo, z prawego końca w lewo, 120 px/s).
- LS_PACING (0x450730): na końcu terenu 50 % skraj (0x465600: 1/3 okrzyk, LS_IDLE), inaczej
  zawraca; Claw w strefie → LS_HOME.
- LS_IDLE: co 1000 ms losowa z 5 póz; Claw w strefie → LS_HOME; inaczej po 4 s co klatkę
  20 % → LS_PACING.
- Cios: ~850 ms (klatki 200 – 417 ms, 202, 203, 204 – 267 ms, 202, 201), rani przy klatce
  204 (517 ms), 10 życia, prostokąt wysoki (-137,-27)–(0,-7), niski (-137,20)–(0,40).
- CLAW.EXE porusza tylko obiekty wokół ekranu: oficer 665–790 px od Clawa stał, ruszył przy
  347 px, inny chodził jeszcze 534 px od Clawa – w ReClaw ~600 px w bok i 400 w pionie.
- W ReClaw: `RauxMovesAIStateComponent` z `<HomeMode>Officer</HomeMode>`; stany MeleeAttack
  i DuckMeleeAttack oficera usunięte. Test `tests/touch/l1.txt`: przebieg stanów jak w
  oryginale (cios, spacer, postój na końcu terenu), trafienia 2 (oryginał 1–2).
- Do zrobienia: oficer z poziomu 2 (ta sama logika, trzeba sprawdzić parametry), żołnierz
  (logika `Soldier` 0x48dc20), reakcja na trafienie (LS_HITHIGH/LOW bazowe 0x450c90).

## Oficer z poziomu 2 i nietykalność Clawa (dbb80cc9)

- Oficer z poziomu 2 (`tests/touch/l2.txt`) ma w CLAW.EXE te same liczby co z poziomu 1:
  strefy 100 x 40, margines 100, prostokąty ciosu, szansa 99; teren z poziomu.
- Nietykalność po trafieniu: oficer tnący bez przerwy (cios co 834 ms) trafia co drugim
  ciosem (co 1667 ms), a dwa ciosy LaRaux 850 ms po sobie trafiają oba – więc 834–850 ms.
  ReClaw: 845 ms (było 500).

## Żołnierz z poziomu 1 (8bd2cc2e)

Logika `Soldier` (0x48dc20): obiekt 0x4a8, konstruktor 0x48dd90, vtable 0x51124c na wspólnej
klasie 0x44d900; nadpisuje 0x10 (mapa stanów: LS_HOME 0x48e740, LS_IDLE 0x48e9a0, LS_FIRING
0x48ec70), 0x64 (skraj → LS_IDLE 0x48e920) i 0xc0 (strzał 0x48e8e0 / 0x48eae0).

- Strefy: 3/4 – 80 px w bok, 1/2 – 300, 0 – 400; 50 w górę/dół; teren bez granic (MinX/MaxX
  w poziomie puste – ±2³¹), więc chodzi do krawędzi podłogi.
- LS_HOME: twarzą do Clawa; strefa 3/4 → cios (prostokąt [0x248] (-77,-50)–(0,-30));
  strefa 0–2 i Claw niewidoczny (0x4ce620, ±50 px w pionie, na ekranie) → LS_IDLE; widoczny →
  (raz okrzyk) strzał, nie wcześniej niż 500 ms po poprzednim (inaczej LS_HOME w następnej
  klatce); strefa 5/6 i widoczny → strzał, inaczej bazowe LS_HOME (spacer).
- Strzał: animacja `LEVEL_SOLDIER_STRIKE` (na poziomie 2, gdy Claw kuca, `STRIKE2` i kula
  10 px niżej – `[0x5360ac]` to numer poziomu); kula `Bullet` / `LEVEL_MUSKETBALL` z (±65, -38),
  500 px/s, obrażenia 10; LS_FIRING ~1270 ms.
- LS_IDLE: co 1000 ms jedna z dwóch póz; widzi Clawa → LS_HOME; po 4 s na tik 5 % → spacer.
- Test `tests/touch/l1soldier.txt` (żołnierz na 8545, Claw 200 px od niego): oryginał strzał
  0,63 s, trafienia 1,62 i 2,96 s; ReClaw 0,68 s, 1,57 i 2,87 s.
- Do zrobienia: żołnierz z poziomu 2 (strzał z przysiadu), reszta wrogów.

## Żołnierz z poziomu 2 i kucający Claw (4805d544)

- Żołnierz z poziomu 2: te same liczby co z poziomu 1; gdy Claw kuca, strzela z przysiadu
  (`LEVEL_SOLDIER_STRIKE2`, klatki 400–405, ~770 ms, kula 10 px pod jego środkiem).
- Prostokąt Clawa w CLAW.EXE (CrazyHook `MoveRect`): stojąc (-16,-52)–(16,60), kucając
  (-16,10)–(16,60), także w klatce trafienia. ReClaw (bez Box2D) zostawiał kucającemu tylko
  dolne koło (20 px), więc niskie kule przelatywały – teraz ciało kucającego to dolna część
  prostokąta od 10 px pod środkiem (y+9…+54, 45 px).
- Zostało: w oryginale trafiony kucający Claw dalej kuca; w ReClaw wstaje (stąd mniej
  trafień w teście kucania: 3 zamiast 5).

## Szczur, mewa, ryba – dotyk (e35c939c, c6d9b56f)

RecLog loguje teraz `AttackRect`, `AttackTypeFlags` i `Damage` obiektów (`ar= at= dmg=`).
- Szczur (logika `Rat` 0x47f0c0): `AttackRect` zawsze pusty – nie rani dotykiem. Bomba
  (`RatBomb`): 500 px/s, wybuch (-46,-7)–(57,94), 15 obrażeń; wybuch zabija też szczura.
- Mewa (`Seagull` 0x48a020): `AttackRect` (-26,-5)–(-5,22) tylko w klatce 203 ciosu (stan
  2003), 10 obrażeń – rani tylko dziobnięciem.
- Ryba (`Fish` 0x443020): `AttackRect` (-19,-30)–(24,13) ustawiony cały czas (pływanie 2069 i
  ugryzienie 2065), 10 obrażeń – rani dotykiem.
- Oficer: `AttackRect` (-1,-1)–(1,1) – jego cios liczy kod klasy, nie prostokąt.

## Katherine (fb93d51a)

Logika `Katherine` (0x4555d0): obiekt 0x4a0, konstruktor 0x455740, vtable 0x50fb18 na klasie
bossa 0x40e5c0 (jak LaRaux). Mapa stanów: LS_JUMP 0x456ad0, LS_FLIP3 0x456b70, LS_HOME
0x4562b0, LS_IDLE 0x4564d0; nadpisuje też przygotowanie klatki 0x456060, 0x48 (0x456160),
skraj 0x456440, LS_JUMP 0x7c (0x456550).

- Strefy: 0 – 500 px, 1/2 – 200, 3 – 100, 4 – 50 w bok, 40 w górę/dół; teren bez granic.
- LS_HOME: twarzą do Clawa; strefa 4 → 50 % krok w tył, inaczej kopnięcie (STRIKE2,
  prostokąt (-48,-45)–(1,-7), dźwięk STAB2/STAB3); strefy 1–3 → na tik ([0x3ec] = rand % 1000)
  < 400 bicz (STRIKE1, (-175,-22)–(-13,9), okrzyk 00470000/00470003, WHIP1), 400–599 salto
  (LS_JUMP), inaczej czeka; strefa 0 i 5/6 → bazowe (podejście / spacer).
- LS_JUMP 0x456550: cel = X Clawa ± (200 + rand % 201) po drugiej stronie Clawa, musi być
  podłoga i widoczność; lot ~620 ms (625 px/s), po wylądowaniu LS_FLIP3, potem LS_HOME.
- 0x456060: cios Clawa z przodu w strefie 3/4, na tik 20 % → salto (nie w trakcie ciosu).
- Prędkości: podejście 188 px/s, krok w tył 167, spacer 120; ciosy po 5 obrażeń.
- Walki (`tests/bossfight/l4.txt`, „godhits”): oryginał 25–26 trafień Clawa, ReClaw 25–28.

### Dlaczego w ReClaw nie było salt (8c16e278, 3d3cdaf2)

- Salto leci zawsze *za* Clawa, 200–400 px. Arena ma podłogę ok. 18304–18815, więc salto
  udaje się tylko, gdy Claw jest blisko środka, a Katherine stoi od strony ściany.
  Gdy Claw stoi przy ścianie, a ona od środka, cel wypada za ścianą – oryginał wtedy też
  nie skacze (sprawdzone: Claw zepchnięty pod ścianę → 0 salt w obu).
- Wszystkie salta w walkach oryginału: Claw 18455–18667, Katherine od strony ściany.
  W ReClaw Claw od ok. 10 s przechodzi za nią i stoi pod prawą ścianą – 0 udanych prób.
- Test z Clawem trzymanym na środku (`tests/bossfight/l4flip.txt`): oryginał ok. 7 salt/min,
  ReClaw ok. 5/min (próby nieudane tylko przez ścianę). Sama logika salta się zgadza.
- Poprawione po drodze: cel salta – dowolne miejsce z podłogą (było: tylko jej ścieżka,
  35 px od ścian); Claw trafiony w intro może się ruszać; cios w tej samej klatce co
  kierunek przepada (CLAW.EXE) – do 8 s walki pozycje Clawa zgadzają się z oryginałem.
- Rozjazd po ok. 8 s miał dwie stałe przyczyny (521a763d), nie tylko trafienia w powietrzu:
  - start: w oryginale pierwszy bicz 0–0,4 s po wylądowaniu Clawa na stagerze (ReClaw czekał
    1,5 s, a zanim Claw spadł, Katherine odchodziła spacerem – miała „ostatnią strefę” 5);
  - rytm: między biczami oryginał pokazuje klatkę 200 i co tik 100 ms losuje od nowa –
    bicz co ok. 0,7 s; ReClaw puszczał animację bicza dalej i decydował dopiero, gdy się
    zawinęła (bicz co ~1 s, a w przerwie „bicz” bez obrażeń).
- Po poprawkach (5 walk): salta 2 / 2 / 0 / 0 / 1 (oryginał 0–5), bicze 30–43 (43–50),
  Claw przy ścianach 21–55 % czasu (oryginał 5–32 %).
- Zostaje: trafienie Clawa w górę skoku. Oryginał (2 z 2 przypadków): Claw leci dalej
  do szczytu i tam wisi ok. 340 ms (klatki 11–13), potem spada; trafiony w spadaniu – wisi
  od razu 370–420 ms. ReClaw zatrzymuje go od razu w miejscu trafienia na ~300 ms.

## Wolvington (22.12, z dekompilacji)

Logika `Wolvington` (0x4a36c0): konstruktor 0x4a3830, vtable 0x511b1c na klasie bossa 0x40e5c0.
Losowanie `r = rand % 1000` tylko na tiku co 100 ms.

- Strefy: 0 – 500 px, 1 – 300, 2 – 200, 3 i 4 – **56** w bok; 40 w górę/dół; w poziomie nie ma
  własnego terenu (MinX/MaxX puste).
- LS_HOME (0x4a44d0): strefy 0–2 (56–500 px): r < 100 magia, < 300 bieg z ciosem, inaczej marsz.
  Strefy 3–4 (< 56 px): r < 500 cios (LS_SUPPERCUT, a gdy Claw kuca – miecz nisko), inaczej, także
  w każdej klatce między tikami, krok w tył (LS_MOVEBACK, 75–125 px, 150 px/s).
- Marsz (0x4a4e20): 60 px/s, na tiku 1 % magia i 1 % bieg; dalej niż 300 px – 120 px/s.
- Magia (0x4a4600–0x4a48a0): przed **każdym** strzałem nowe k = rand % 4: nieparzyste – nisko
  (STRIKE4, +10 px, WMAGICLOW), parzyste – wysoko (STRIKE3, −20 px, WMAGIC), k = 3 – ostatni. Seria nie
  ma więc stałej długości (średnio 4). 65 px przed nim, 300 px/s, 5 obrażeń.
- Bieg (0x4a4cc0): 480 px/s, animacja 4× szybsza, aż Claw będzie bliżej niż 56 px – wtedy zawsze
  hak (STRIKE2).
- Ciosy: hak (-59,-63)–(-36,-8) w klatce 5, miecz (-95,1)–(-24,42) w klatce 3; po 5 obrażeń.
- Obrona (0x4a42e0): Claw macha mieczem w jego stronę z mniej niż 56 px – 99 % odskok o 100 px
  (LS_JUMPBACK), także w trakcie jego ciosu; nie skacze, gdy za nim nie ma miejsca. Miecza **nie
  blokuje** (0x44ecb0) – trafia się go pod ścianą albo z dalej niż 56 px.
- Po trafieniu (300 ms) od razu bieg z ciosem i 500 ms nietykalności (0x4a4380).

Co było źle w ReClaw: ciosy z 56–200 px, a bliżej niż 56 px żadnych; blok miecza 50 %; serie 1–4
strzałów na przemian; decyzja co 400 ms; kontra dopiero 500 ms po trafieniu.

`tests/bossfight/l6.txt`, 4 walki po 25 s: ciosy z ok. 50 px (było 34–200), Claw trafiony 6–9 razy
(było 1–6), Wolvington 1–4 (0–3). LaRaux, Katherine, oficer i żołnierz: przebiegi identyczne jak
przed zmianą. Z żywym oryginałem jeszcze nieporównane.

## Klasa bazowa przeciwnika – reguły wspólne (22.12, z dekompilacji)

Mapa stanów 0x44e1f0, przygotowanie klatki 0x44e880.

- Pozycja przeciwnika jest liczbą zmiennoprzecinkową, więc prędkości są takie jak w kodzie – podwójny
  ułamek (`docs/DEKOMPILACJA.md`) dotyczy tylko Clawa. Domyślnie: marsz 60, szybki 120, spacer 120,
  krok w tył 150 px/s.
- Koniec podłogi albo ściana (0x43f000) staje się na stałe końcem jego terenu.
- Claw poza wszystkimi strefami 500 ms (strefa 5): raz LS_IDLE; LS_IDLE (0x450a70): Claw w strefie –
  LS_HOME, inaczej po 2 s 1 na 201 klatek – LS_PACING (0x450730: na końcu terenu 50 % LS_IDLE).
- LS_FASTADVANCE (0x450450): strefa 2 – marsz, 3/4 – LS_HOME. Marsz (0x450230): strefa 0 – szybki.
- LS_JUMPBACK (0x44fe20): 100 px od Clawa, tylko gdy jest tam podłoga i nie ma ściany.
- Trafienie (0x44ecb0): 300 ms nietykalności, odrzut 200 px/s malejący o 25 co klatkę.

## Gabriel, Marrow, Aquatis, Red Tail, Omar – porównanie (23.12, z dekompilacji i pod Wine)

Ten sam układ po obu stronach: Claw na stagerze albo postawiony obok bossa, 60 s, GOD.

| Boss | CLAW.EXE | ReClaw przed | ReClaw teraz |
|---|---|---|---|
| Gabriel (0x445740) | strzał armaty 0,65 s po rozkazie, bomby tak samo; rozkaz do pirata 0,22 s | 0,1 s; 0,13 s; 0,6 s | 0,62 s; 0,62 s; 0,22 s |
| pirat Gabriela (0x4866e0, 0x486720) | 43373,5038, bieg 480 px/s do 43207, skok 207 px w górę, ląduje 42901,5211 po 1,08 s | pojawia się na dole | ta sama droga, skok 1,07 s |
| Marrow, Claw 560 px dalej (0x45bb90) | chodzi 40995–41136 po 120 px/s, postoje 1–4 s | strzał co 1,53 s | chodzi 40996–41136; strzela od 600 px (ekran szerszy niż 640) |
| Marrow, Claw przy nim, 18 s (0x45b6b0) | 7 strzałów, 15 ciosów, 8 kroków | – | 9 strzałów, 12 animacji ciosu (powtórki pod rząd liczone raz), 5 kroków |
| Aquatis (0x405310) | cios po 1 s postoju, gdy Claw do 200 px w bok i 40 w pionie; co ok. 1,4 s, z drugim postojem (0,94 s) dłużej | co 1,35 s z każdej odległości | co ok. 1,4 s, tylko do 200 px |
| Red Tail (0x482ef0) | strefy: 4 – do 100 px, 3 – 200, 2 – 300, 1 – 600, 0 – 2000, 5 – poza nimi | numery o jeden za wysokie | jak w oryginale; skok w dół 0,45 s, w górę 0,95 s |
| Omar (0x466c10, 0x466dd0) | 43 s z Clawem na jego poziomie: ani jednego strzału; na półce 5 % co 100 ms | strzelał i bił od razu | stoi za pierścieniem, na półce strzela |

- **Marrow**: r = rand % 121; Claw 100–300 px dalej: < 100 nóż, < 120 krok naprzód; do 100 px: 40 % krok w tył, inaczej nóż.
  Gdy go widzi (50 px w pionie, na ekranie) i minęło 1–4 s od ostatniego strzału – pistolet (0x45bf90). Przed ciosem Clawa,
  na takcie 100 ms: 20 % odskok, 40 % podskok (0x45b490). Papuga niesie go na drugą półkę – zakres chodzenia liczy się tam od nowa.
- **Omar**: [0xe1c] = 1, dopóki ma pierścień. Wtedy strzelanie (0x466dd0) jest wyłączone, a trafienia przyjmuje 0x466800 (tylko
  właściwy miecz). Bez pierścienia ciosy przyjmuje 0x466750, a pociski kończą się blokiem. Lot na drugie miejsce wyłącza dotyk.
  Magiczny miecz w ReClaw nie ma ostrza, więc jego płomień z odległości do 120 px liczy się jak cios.
- Drugiej fazy Omara nie dało się nagrać w oryginale (skrypt nie daje mieczy) – jest tylko z kodu.

## Do zrobienia

- Klasa bazowa przeciwnika z CLAW.EXE (stany jako wskaźniki na metody w `[obj+4]`,
  mapa stanów 0x53a888): chód, decyzja o ciosie / bloku / odskoku – wspólna dla
  LaRaux, Katherine, Wolvingtona i zwykłych przeciwników.
- Katherine: w ReClaw stoi i bije w miejscu; w oryginale chodzi tam i z powrotem.
- Pozostali bossowie: pomiary jak dla LaRaux.
- Wstęp w ReClaw kończy się 0,2–0,3 s wcześniej niż w oryginale – do znalezienia.
