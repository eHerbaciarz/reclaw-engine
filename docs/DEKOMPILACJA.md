# CLAW.EXE w Ghidrze

Pełna dekompilacja CLAW.EXE (wersja z CrazyHookiem 1.4.5.4, SHA-256 `33cf6e26…95004c6`) w Ghidrze 11.4.2:
5365 z 5366 funkcji ma pseudokod. Sam pseudokod i plik gry **nie trafiają do repo** – tu są tylko
ustalenia, adresy i skrypty.

Sama automatyczna analiza pomija ok. 1300 funkcji, w tym większość logik obiektów (gra woła je przez
wskaźniki). `Seed.java` dodaje je i nadaje nazwy z `names.txt`.

```bash
analyzeHeadless proj claw -import CLAW.exe
analyzeHeadless proj claw -process CLAW.exe -scriptPath scripts/original/ghidra \
    -preScript Seed.java $PWD/scripts/original/ghidra/names.txt -postScript DumpAll.java /tmp/out
```

`emu.py` i `emu_jump.py` (Python, `pip install unicorn`; CLAW.exe w bieżącym folderze) uruchamiają
oryginalny kod ruchu i skoku w emulatorze procesora – bez Wine i bez reszty gry.

## Dlaczego oryginał chodzi szybciej, niż ma w kodzie (rozwiązane 22.12)

Prędkość to 225 px/s, a zmierzone jest ok. 270. Przyczyna: zamiana przesunięcia na całe piksele
(0x421f90 dla X, 0x422000 dla Y) dolicza ułamek dwa razy – raz do reszty, drugi raz w samym
przesunięciu. Klatka 17 ms: 3,825 px z kodu, średnio 4,65 px na ekranie. Zysk zależy więc od długości
klatki, czyli od odświeżania. Kod z CLAW.EXE w emulatorze (px/s):

| z kodu | 50 Hz | 60 Hz | 75 Hz | 85 Hz | 100 Hz | 120 Hz | 144 Hz |
|---|---|---|---|---|---|---|---|
| 225 chód | 225 | **270** | 275 | 275 | 250 | 290 | 306 |
| 285 po rozpędzie | 315 | **330** | 345 | 320 | 370 | 325 | 426 |
| 300 kocimiętka | 300 | **360** | 375 | 335 | 300 | 360 | 324 |
| 200 drabina | 300 | **220** | 250 | 225 | 200 | 240 | 256 |
| 250 drabina, kocimiętka | 300 | **260** | 250 | 265 | 300 | 260 | 356 |

Pomiary pod Wine (60 Hz): chód 266–275, w ReClaw 270 i 332.

**Decyzja MK (22.12): tego błędu nie przenosimy – ReClaw ma chodzić zawsze tak samo, niezależnie od
odświeżania.** Prędkości są stałe (wzorzec: oryginał przy 60 Hz), a logika idzie stałym krokiem
(`GameLogicFps`). Sprawdzone zegarem ściennym: limit obrazu 30 / 60 / 120 i logika 60 oraz 30 kroków
na sekundę (3DS, PS2) – chód 269–272 px/s, skok 145–146 px, z rozpędu 170–171 px.

Do decyzji: drabina ma w ReClaw 241 px/s (z nagrania MK), oryginał przy równych 60 Hz 220; kocimiętka
350 zamiast 360.

## Skok (0x41ca10)

Cel rośnie z czasem trzymania do 250 ms: 145 px, 170 po rozpędzie, 195 z kocimiętką. Kod w emulatorze
dochodzi do tych wartości przy każdym odświeżaniu od 30 do 144 Hz. Przy 60 Hz: szczyt po 366 ms,
lądowanie po 716 ms. ReClaw od 22.12: 145 px (wcześniej 134 z pomiaru pod Wine; skąd wzięło się 134,
nie wiadomo – do szczytu brakuje tam ostatnich 3 klatek).

## Zasięg zbierania

Pole Clawa do zbierania (px od środka): 22 przed i 15 za nim, 45 w górę, 52 w dół (0x4181b5, 0x4183ad).
Pole przedmiotu: grafika + 6 px z boków, 10 w górę, 2 w dół – skarby (0x471a23), `SpecialPowerup` (0x472122),
`BossWarp` (0x472541), `CursePowerup` (0x4727a6); sama grafika – kawałek mapy (0x471e8c), zdrowie, magia, amunicja (0x47297d–0x472d7d).
Kruszące się słupki wracają dopiero po śmierci Clawa (0x4a1430).

## Skarby ze skrzynek (`BouncingGoodie` 0x40ebb0)

Grawitacja 800 px/s² (0x40f9b0). Prędkość początkowa w px/s, w górę:

| Skąd | W bok | W górę | Kod |
|---|---|---|---|
| `FrontCrate`, `BehindCrate` (tylko pole `powerup`) | 0 | 300, start 24 px nad środkiem | 0x473370, 0x4751a0 |
| `FrontStatue`, `BehindStatue` | wachlarz co 25, od −25·n/2 | losowo 200–500, start 24 px wyżej | 0x40faa0 |
| stosy (`Crate`) i wrogowie, 1 skarb | losowo od −200 do 200 | losowo 200–500 | 0x42fc10 |
| stosy i wrogowie, kilka skarbów | wachlarz co 25, od −25·n/2 | losowo 200–500 | 0x42fc10 |

Lądowanie: prędkość pionowa × −0,5 (najwyżej 500), pozioma bez zmian, dźwięk `PUBOUNCE1`; po czwartym
lądowaniu koniec lotu (0x40f620, 0x40f760). Ściana: pozioma × −0,5, sufit: pionowa odwrócona (0x4df490).
Skarb można zebrać dopiero po 125 ms (0x40f550) – w ReClaw od razu.

Uproszczenie w ReClaw: przy wrogach z kilkoma skarbami oryginał liczy miejsce w wachlarzu także dla
pustych pól, więc skarb z pola `powerup` leci dalej w prawo; ReClaw rozkłada je równo.

Pojedyncze skrzynki (0x473149) przyjmują ciosy na całej grafice. Element stosu (0x434c30)
ma własne granice od −20 do +20 w obu osiach. ReClaw sprawdza te prostokąty w klatce
kontaktu z ANI (pole unk3), niezależnie od dźwięku zamachu. Spadająca skrzynka nie
może później wejść w obszar obrażeń pozostawiony przez ten sam cios.

Zasięg ciosów w prawo w pikselach względem gracza (0x41f270). W lewo odwraca się X.

| Cios | X | Y |
|---|---|---|
| Stojąc i w skoku | 30…112 | −2…19 |
| W kucki | 30…105 | 19…37 |
| Kopnięcie i pięść | 0…56 | −2…19 |
| Podbródkowy | 0…56 | −19…19 |

Wybór ataku (0x41eb30 i 0x41ec30) uwzględnia odległość od celu. Dla przeciwników
ReClaw przybliża oryginalne pole trafienia szerokością ciała. Próby 37–40 w tests/physics
obejmują pojedynczą skrzynkę na poziomie 7 i stos 45 na poziomie 1.

Stos (`FrontStackedCrates`, `BackStackedCrates`, 0x490b20): po jednej skrzynce na `powerup` i każde
niezerowe pole `userRect1`, `userRect2` (left, top, right, bottom), od dołu. `height` nie jest używane.
Skrzynki stoją co 40 px od `y` obiektu w górę i nie opierają się o podłogę. Skrzynka `Crate` (0x434c30, 0x435990) rusza
się tylko, gdy niższa zaczyna się rozbijać (0x4358b0): przyspieszenie 2000 px/s², najwyżej 500 px/s, do 40 px nad
następną albo do `y` obiektu; przy prędkości ponad 200 px/s odbija się raz z połową prędkości. Pojedyncze skrzynki
(`FrontCrate`, `BehindCrate`) nie ruszają się wcale.

Pułapki ognia na poziomie 14 (`LAUNCHLEFT`, `LAUNCHRIGHT`): obrazek w czasie strzału przesuwa się w oryginale o 1–2 px
(przesunięcia z .ANI); ReClaw od f8d5c062 ma to samo, klatka po klatce.

## Które obiekty się ruszają (0x42c680, 0x4d5cf0)

Gra porusza obiektami w prostokącie wokół środka widoku: zwykłe 2,5 × widok 640×480 (800 px w bok, 600 w
pionie), windy i podobne 4 ×, checkpointy 1,3 ×. Pod Wine pierwszy oficer z poziomu 1 (1092,4280) stoi
4 s od startu poziomu, potem chodzi 982–1280, choć Claw jest jeszcze na dole.

## Zwykli przeciwnicy: LS_HOME każdego z nich

Strefy (0x43f480), Claw od przeciwnika: 4 najbliżej, 3, 2 do 200 px (niedźwiedź 150), 0 do 500, ±40 px w pionie.
Marsz 60 px/s, bieg 120 (pirat 240, niedźwiedź 300), krok 150 px/s: w tył o 75–125 px (0x4407a0), naprzód na
40–80 px od Clawa (0x440a70). Krok, który nie mieści się w jego zakresie, przepada. W ReClaw:
`RauxMovesAIStateComponent`, `<HomeMode>` Guard, Pirate, Hook, Bear.

| Przeciwnik | Kod | Strefa 4 | Strefa 3 | Strefa 2 | Dalej |
|---|---|---|---|---|---|
| Strażnik 1 i 2 | 0x49b060 | do 100 px: pół na pół cios albo krok w tył, bez miejsca – cios 99/421, inaczej pauza 0,3–0,6 s | do 110 px: cios 99/121, krok naprzód 20/121 | marsz | bieg |
| Pirat Red Taila | 0x485fd0 | do 60 px: pół na pół cios albo krok w tył | do 100 px: cios 99/121, inaczej krok naprzód | marsz, czasem cios (potem 2 s przerwy) | bieg |
| Hak | 0x4368d0 | STRIKE2 co 1 s | jak 4 | STRIKE1 co 1 s albo marsz | bieg |
| Niedźwiedź | 0x40abe0 | do 50 px: uścisk, najwcześniej 1 s po poprzednim | do 100 px: cios 99/421, inaczej pauza | marsz | bieg |

Strażnicy w bezczynności (0x49b2c0, 0x49b360) nie zwracają uwagi na Clawa: IDLE1, do 2 s bez ruchu, IDLE2,
potem chodzenie. Piraci Gabriela (0x4851d0) widzą Clawa z każdej odległości.

Uścisk (0x40ad50–0x40af50): 350 ms chwytu, potem do 3 s, −1 zdrowia co 100 ms, Claw 30 px przed
niedźwiedziem. Dziesięć naciśnięć dowolnego przycisku uwalnia. Klatki niedźwiedzia 302/303/304, Clawa 450/451/452.

Ciosy na 10 s, Claw stoi obok, CLAW.EXE pod Wine i ReClaw w tym samym miejscu:

| Przeciwnik | CLAW.EXE | ReClaw wcześniej | ReClaw teraz |
|---|---|---|---|
| Kameleon (0x422e60) | 7 | 40 | 8–12 |
| Strażnik 1 / 2 | 7 / 6 | 18 / 24 | 8–9 / 9 |
| Hak | 10 | 19 | 10 |
| Pirat Red Taila | 11 | 19 | 11–23, zależnie od miejsca na krok w tył |
| Krab pustelnik (0x44c850) | 6 | 31 | 7 |
| Rzezimieszek (0x439e60) | 15 pchnięć + 5 noży | 19 pchnięć | 13–15 + 4–5 |
| Złodziej | 7 | 9 | 8 |
| PegLeg | 8 | 13 | 8 |

Tygrys i syrena miały podobne tempo już wcześniej. Mercat (0x462b40, 0x462ba0) po każdym
ataku, trafieniu i odskoku czeka 1–2 s: 6 ataków na 10 s, ReClaw wcześniej 17, teraz 6–7.

Odskok przed ciosem Clawa (LS_JUMPBACK 0x44fe20: 100 px w tył, ok. 0,31 s): piraci Red Taila (0x485d90) i strażnicy
(0x49ae30; strażnik 1 dopiero od poziomu 6), Claw w strefie 3 lub 4, nie w trakcie ciosu. Szansa 90 %, po każdym
odskoku o 30 mniej, co najmniej 0,5 s przerwy. Pod Wine pirat odskoczył z 99 na 194 px. Tak samo mają Mercat
(0x462a40, pod Wine z 62 na 156 px w 333 ms) i syrena, ale ona tylko na poziomie 12 (0x48d380, tylko z kodu – nie
zmierzone). Próba przepada także wtedy, gdy przeciwnik jest w trakcie własnego ciosu. Granice to MinX / MaxX z poziomu.

PegLeg (0x46b7e0, 0x46bec0, 0x46c2d0): Claw bliżej niż 200 px – przewrót od niego, dalej – do niego, 150 px,
250 px/s; bez miejsca strzela. Po trafieniu 2 s bez przewrotów (0x46c830).

Rzezimieszek, złodziej, syrena i Mercat – cały ruch (23.12). `<HomeMode>` CutThroat, Thief, Siren, Mercat.

| Przeciwnik | Kod | Zasady |
|---|---|---|
| Rzezimieszek | 0x439e60, 0x43a020 | widzi Clawa (50 px w pionie, na ekranie) – nóż, co 1,5 s, na poziomie 3 co 2 s; do 75 px 99/121 pchnięcie; nie widzi – postój 4 s i więcej, potem chodzenie 120 px/s |
| Złodziej | 0x488ef0, 0x489010 | widzi Clawa – strzała co 1,5 s; nie widzi – postój (od 2 s, 1/201 na klatkę), chodzenie |
| Syrena | 0x48d460, 0x48d500, 0x48d7b0 | 1–2 s namysłu; do 200 px śpiew, do 300 px 25 %, do 500 px 50 % podejście, inaczej śpiew; śpiew: 4 nuty co 300 ms od klatki 202, 200 px/s, następny po 4 s |
| Mercat | 0x462b40, 0x462ba0, 0x462de0, 0x463400 | 1–2 s namysłu; widzi Clawa (50 px w pionie, na ekranie) – trójząb z klatki 203, (−28, 0), 400 px/s, 20 obrażeń, i od razu znów namysł; nie widzi – do 150 px cios, do 300 px podejście 150 px/s, do 500 px bieg 300 px/s, dalej chodzenie 120 px/s; postój od 2 s, potem 20 % na klatkę |
| Mercat, blok | 0x462f50 | pocisk z pistoletu: poziom 11 – 25/101, poziom 12 – 50/101 |

| Zmierzone | CLAW.EXE | ReClaw wcześniej | ReClaw teraz |
|---|---|---|---|
| Rzezimieszek: nóż po rozpoczęciu rzutu, cały rzut | 0,57 s, 0,67 s | 0,88 s, 0,88 s | 0,53 s, 0,63 s |
| Złodziej: strzała, odstęp strzałów | 0,68 s, 1,50 s | 0,85 s, 1,43 s | 0,65 s, 1,50 s |
| Syrena: pierwsza nuta, cały śpiew | 0,20 s, 1,90 s | 0,77 s, jedna nuta co 1,8 s bez końca | 0,18 s, 1,88 s |
| Mercat: trójząb po rozpoczęciu rzutu, odstęp rzutów | 0,18 s, 1,2–1,6 s | – | 0,15 s, 1,2–2,1 s |

Gdy Claw jest w strefie, ale go nie widać, oryginał przeskakuje co klatkę między LS_HOME a LS_IDLE; w ReClaw stoją.
Podchodzenia syreny nie udało się nagrać (Claw spadał z półki) – jest tylko z kodu.
Tak samo podchodzenie i cios Mercata do niewidocznego Clawa oraz jego blok. Blok miecza (0x4630a0, zależny od rodzaju
ciosu Clawa) nie jest rozpracowany – zostało 10 % jak dotąd. W dwóch nagraniach oryginału Mercat, który rzucił w Clawa
stojącego ok. 20–45 px od niego, sam zginął od swojego rzutu; w ReClaw tego nie ma.

## Pułapki (zmierzone pod Wine, zgodne z kodem)

| Pułapka | Kod | Oryginał | ReClaw wcześniej |
|---|---|---|---|
| Strzałki i kule ognia ze ścian (`TProjectile`, L9, 10, 13, 14) | 0x49ba00–0x49c380 | strzał od razu po wejściu Clawa w prostokąt, potem przerwa `speed` ms (domyślnie 500; w poziomach 250–5000), pocisk `speedX`/`speedY` px/s (100–1000), opóźnienie pierwszego strzału `smarts`, 5 obrażeń | przerwa 650 ms przed strzałem (L14: `speed`), zawsze 490 px/s, kule ognia 10 obrażeń |
| Kolce (`FloorSpike`) | 0x463db0, 0x4a2010 | wspólny zegar: w górze, gdy (czas − opóźnienie) % (on + off) ≤ on, klatka 100 ms, ranią dopiero całe wysunięte, 10 obrażeń | klatka 75 ms, raniły od przedostatniej |
| Piły (`SawBlade`) | 0x4640a0 | ten sam zegar, 1,5 s + 1,5 s, ranią tylko przy kręceniu, 10 obrażeń | cykl ok. 2,5 s, 5 obrażeń |
| Armaty na wieżach, czaszki | 0x4153f0, 0x414e10 | kula co 3 s, 500 px/s, 10 obrażeń, także kule szczurów | co 1–2 s losowo, 675 px/s, 20 obrażeń |
| Gejzery lawy | 0x457910–0x457b80 | bez przerw, klatki 10–12 dwa razy (cykl 1,8 s), prostokąty 0x50fc30 | 1,5 s przerwy, inny kształt |
| Paszcze lawy | 0x459800–0x459b00 | bez przerw, klatka 50 ms (cykl 1,1 s), prostokąty 0x50fe48 | klatka 70 ms, 1 s przerwy |
| Ręka z lawy | 0x4581d0–0x458de0 | `smarts` kul pod rząd, przerwa `speed`; kula zawsze tym samym łukiem w stronę Clawa (387, −687 px/s, 2000 px/s²); sama ręka nie rani | jedna kula, celowana w Clawa, ręka raniła |

Opary (`GooVent` 0x449de0) i dmuchawa (`GroundBlower` 0x44a8d0, skok 450) sprawdzone – bez zmian.
Klatki .ANI na ekranie trwają do pełnej 1/60 s: 60 → 67 ms, 70 i 80 → 83 ms.

## Klatki .ANI (0x4c8550)

Klatka ma 20 bajtów; po fladze dźwięku i dwóch polach jest tryb przesunięcia, a (x, y) na bajtach 14–17:
1 – klatka rysowana o (x, y) od obiektu, tylko ta (x odwrotnie przy odbiciu, 0x4d3dfb, 0x4d4260); 2 – obiekt przesuwa się o (x, y); 3 – staje w (x, y).
ReClaw robi tryb 1. Tryb 2 mają tylko `POINTS`, `FLOAT` i `RAUX/LIFTED`. Ostatnia klatka z trybem końca 9 zostaje na ekranie.

Śmierć na kolcach (0x418d20, 0x41d800): zaczyna się, gdy punkt pod środkiem stóp (x, y + 61) jest w kafelku śmierci; życie znika po ostatniej klatce
(3 × 1 s), na której Claw zostaje.

## Komunikaty na ekranie (0x42c780)

Biały Arial 12 × 8 px (0x423310), u góry na środku, 5 s, licznik stoi w pauzie. „Your game has been saved” tylko przy
`FirstSuperCheckpoint` / `SecondSuperCheckpoint` (0x42481e); po użyciu kodów oryginał nie zapisuje i pisze „Your game was not saved because you cheated!”
(0x4247de) – tak samo ReClaw.
Blokada (0x46f64a) dotyczy tylko flag; koniec poziomu zapisuje się zawsze. Na dalszych poziomach tej samej gry (0x46ea93, 0x46f632) oryginał nie zapisuje
bez żadnego napisu, ReClaw pokazuje go i tam. Kody z bitem 1 (0x424431) się nie liczą.

## Własne poziomy

- Poziom bazowy (0x4387d0, 0x4ce150): pierwsza liczba w nazwie poziomu z nagłówka WWD (offset 16). ReClaw bierze go
  ze ścieżki grafik; w 623 poziomach paczki MK oba sposoby dają to samo.
- Plik (0x4cbea0): flaga 2 nagłówka = spakowany; bez niej dane są wprost. Zły plik: komunikat i powrót do menu.
- Start (0x416dd0): 100 zdrowia, 10 kul, 5 magii, 3 dynamity.
- Przedmioty (tabela 0x4735d0, obrazek → wartość, rodzaj, dźwięk): **co się dzieje, zależy od logiki obiektu**
  (`HealthPowerup` 0x10000, `TreasurePowerup` 0x40000, `MagicPowerup` 0x100000, `AmmoPowerup` 0x800000,
  `SpecialPowerup` 0x100), a **ile – od obrazka**. Obrazka nie ma w tabeli: zawsze 100 (0x41e210), czyli jedzenie
  spoza tabeli leczy do pełna. `GAME_MAGICCLAW` = 35. `LEVEL_GEM` jest w tabeli na poziomach parzystych i 13,
  na pozostałych jest tam `GAME_MAPPIECE`; oba kończą poziom.
- `EndOfLevelPowerup` (0x471d90) kończy poziom z dowolnym obrazkiem.
- `DoNothing` bez numeru obrazka: pierwszy w folderze (FRONTPLANT.PID ma numer 0, TORCH2 zaczyna się od 2).
- `AniCycle` i `AniCycleNormal` to jedna funkcja (0x494e60); `GoldPowerup` i `GlitterlessPowerup` też (0x471ce0).
- `GooBubble` (0x4637b0): animowana ozdoba, domyślnie Z 8000. `SlidingElevator` (0x4a0f30): kołek, tak samo długo
  wysunięty jak schowany (speedX, domyślnie 2000 ms). `StandardElevator` (0x4a05c0): winda w obie strony.
- `Stalactite` (0x491f40): obrazek LEVEL_PROJECTILES_STALACTITE, a gdy poziom go nie ma – własny obrazek obiektu;
  autorzy map zrzucają tak beczki, skrzynie i klejnoty.
- Niezrobione: `CustomLogic` (skrypty Lua CrazyHooka, 39 poziomów), `BackgroundLogic`, części walki z
  Aquatisem poza poziomem 12.

## Adresy wszystkich logik obiektów

- `AmbientPosSound` 0x402e30, `AmbientSound` 0x402cd0, `AmmoPowerup` 0x472cb0, `AmuletGemLogic` 0x40d7c0, `AniCycle` 0x494e60, `AniCycleNormal` 0x494e60
- `AniRope` 0x403130, `Aquatis` 0x404510, `AquatisCrack` 0x406740, `AquatisDynamite` 0x407200, `AquatisStalactite` 0x407910, `BackStackedCrates` 0x4909a0
- `BackgroundLogic` 0x409770, `BearSailor` 0x40a020, `BehindAniCandy` 0x4638b0, `BehindCandy` 0x463710, `BehindCrate` 0x4732e0, `BehindStatue` 0x473340
- `BigSoundTrigger` 0x48f660, `BlinkingEyes` 0x463ce0, `BossHealthMeter` 0x495550, `BossStager` 0x4913d0, `BossStagerAttack` 0x491920, `BossWarp` 0x472450
- `BouncingGoodie` 0x40ebb0, `BreakPlank` 0x40fd20, `Bullet` 0x410510, `CannonBall` 0x415940, `CannonButton` 0x415b70, `CanonSwitch` 0x416310
- `CaptainClaw` 0x416ee0, `CaptainClawHit` 0x41e210, `CaptainClawRemoteRacer` 0x42f440, `CaptainClawScreenPosition` 0x4893b0, `Chameleon` 0x422290, `Checkpoint` 0x424470
- `CheckpointAttack` 0x424570, `CheckpointTimer` 0x4950f0, `ChildChar` 0x42f5b0, `ChildLight` 0x45a580, `ChildRibbon` 0x42f760, `ChildScoreNum` 0x42f660
- `ClawDialogBigSoundTrigger` 0x48fca0, `ClawDialogHugeSoundTrigger` 0x48fce0, `ClawDialogSmallSoundTrigger` 0x48fcc0, `ClawDialogSound` 0x48f880, `ClawDialogSoundTrigger` 0x48fb50, `ClawDialogTallSoundTrigger` 0x48fd20
- `ClawDialogTinySoundTrigger` 0x48fd00, `ClawDialogWideSoundTrigger` 0x48fd40, `ClawMultiRacer` 0x42f390, `CoinPowerup` 0x471ce0, `ConveyorBelt` 0x432b70, `CrabBomb` 0x4335e0
- `CrabNest` 0x433ee0, `Crate` 0x434ac0, `CrateHit` 0x473370, `CratePowerup` 0x4730c0, `CrazyHook` 0x435ba0, `CrumblingPeg` 0x4a1430
- `CrumblingPegNoRespawn` 0x4a1230, `CursePowerup` 0x472600, `CutThroat` 0x439170, `DoNothing` 0x463670, `DoNothingNormal` 0x463690, `Dynamite` 0x43bc00
- `Elevator` 0x4a1e40, `EndLevelGem` 0x43dbf0, `EndOfLevelPowerup` 0x471d90, `EnemyDialogSound` 0x48fec0, `FallingDebris` 0x4425a0, `FireBullet` 0x410960
- `FirstSuperCheckpoint` 0x424840, `Fish` 0x443020, `Flare` 0x459c50, `FloorSpike` 0x463db0, `FloorSpike2` 0x464040, `FloorSpike3` 0x464060
- `FloorSpike4` 0x464080, `FrontAniCandy` 0x463820, `FrontCandy` 0x4636b0, `FrontCrate` 0x4732b0, `FrontStackedCrates` 0x490820, `FrontStatue` 0x473310
- `Gabriel` 0x444650, `GabrielBomb` 0x446d50, `GabrielCannon` 0x447950, `GlitterBaby` 0x449bf0, `GlitterMother` 0x449a90, `GlitterlessPowerup` 0x471ce0
- `GlobalAmbientSound` 0x402cb0, `GoldPowerup` 0x471ce0, `GooBubble` 0x4637b0, `GooCoverup` 0x463770, `GooVent` 0x449c70, `GroundBlower` 0x44a440
- `GroundCannon` 0x44abf0, `HealthFrame` 0x494220, `HealthPowerup` 0x4728d0, `HermitCrab` 0x44b500, `HitBurst` 0x4639d0, `HugeSoundTrigger` 0x48f6a0
- `IceBullet` 0x410c40, `JumpSwitch` 0x4552d0, `Katherine` 0x4555d0, `Laser` 0x456c70, `LavaGeyser` 0x457360, `LavaHand` 0x457c20
- `LavaHandProjectile` 0x458670, `LavaMouth` 0x459250, `LightningBullet` 0x410ad0, `LivesFrame` 0x494880, `LogicAttack` 0x4def20, `LogicHit` 0x4def10
- `MagicBullet` 0x4107f0, `MagicPowerup` 0x472ac0, `MapPieceLogic` 0x40c730, `MapProgressLogic` 0x40cae0, `Marrow` 0x45a600, `MarrowFloor` 0x45c380
- `MenuClaw` 0x4614d0, `MenuSparkle` 0x461820, `Mercat` 0x461e50, `Message` 0x494ec0, `MultiStats` 0x495480, `Officer` 0x464850
- `Omar` 0x465870, `OmarBullet` 0x410f20, `OmarShield` 0x4673c0, `OneTimeSteppingStone` 0x4a29b0, `OneWayStartElevator` 0x4a16e0, `OneWayTriggerElevator` 0x4a1700
- `Parrot` 0x467ae0, `PathElevator` 0x4a29c0, `PegLeg` 0x46ac10, `PistolBullet` 0x410680, `PointsIcon` 0x475660, `PowderKeg` 0x470dd0
- `PowerupGlitter` 0x471cf0, `PunkRat` 0x475e90, `Rat` 0x47f0c0, `RatBomb` 0x480090, `Raux` 0x480b40, `RedTail` 0x481ef0
- `RedTailBullet` 0x4114e0, `RedTailKnife` 0x411370, `RedTailPirate` 0x485060, `RedTailSpikes` 0x486a50, `RedTailWind` 0x487070, `RobberThief` 0x4883e0
- `SawBlade` 0x4640a0, `SawBlade2` 0x464350, `SawBlade3` 0x464370, `SawBlade4` 0x464390, `ScoreFrame` 0x493e90, `ScoreRibbon` 0x42f840
- `Seagull` 0x48a020, `SecondSuperCheckpoint` 0x424860, `Shake` 0x48b800, `SimpleAnimation` 0x49ca30, `SingleFrameMessage` 0x494f30, `SinglePlank` 0x48bf90
- `Siren` 0x48c940, `SirenBullet` 0x411090, `SkullCanon` 0x48da20, `SlidingElevator` 0x4a0f30, `SmallSoundTrigger` 0x48f680, `Soldier` 0x48dc20
- `SoundTrigger` 0x48f440, `SpecialPowerup` 0x472000, `Splash` 0x463b00, `SpotAmbientSound` 0x402e50, `SpringBoard` 0x4a1740, `Stalactite` 0x491990
- `StandardElevator` 0x4a05c0, `StartElevator` 0x4a16a0, `StartSteppingStone` 0x4a26d0, `StationaryLight` 0x45a510, `StatusNumberDigit` 0x494fb0, `SteppingStone` 0x4a23b0
- `SteppingStone2` 0x4a2670, `SteppingStone3` 0x4a2690, `SteppingStone4` 0x4a26b0, `StopElevator` 0x4a1720, `SuperCheckpointAttack` 0x424720, `SuperPowerup` 0x472ed0
- `TProjectile` 0x49b890, `TallSoundTrigger` 0x48f6e0, `Tentacle` 0x495870, `TigerGuard` 0x4977b0, `TimerFrame` 0x494b20, `TinySoundTrigger` 0x48f6c0
- `TogglePeg` 0x4a2080, `TogglePeg2` 0x4a2350, `TogglePeg3` 0x4a2370, `TogglePeg4` 0x4a2390, `TowerCannonLeft` 0x499770, `TowerCannonRight` 0x499600
- `TownGuard1` 0x499a10, `TownGuard2` 0x49a1f0, `TreasureCounter` 0x49c3c0, `TreasureLogic` 0x49ca80, `TreasurePowerup` 0x471900, `TridentBullet` 0x411200
- `TriggerElevator` 0x4a16c0, `WaterRock` 0x4a19b0, `WeaponFrame` 0x494550, `WideSoundTrigger` 0x48f700, `WindDebris` 0x4a2c00, `Wolvington` 0x4a36c0
- `WolvingtonBullet` 0x410db0, `WolvingtonLFX` 0x459e00

## Zasięg miecza (nie przeniesione, do decyzji MK)

Prostokąty ciosów względem środka Clawa, patrząc w prawo:

| Cios | CLAW.EXE | ReClaw |
|---|---|---|
| cięcie, cięcie w skoku | x 30…112, y −2…19 (0x41f33d) | x 35…85, y 8…33 |
| cięcie w kucki | x 30…105, y 19…37 (0x41f3e8) | nie porównane |
| hak z dołu | x 0…56, y −19…19 (0x41f833) | nie porównane |
| kopniak | x 0…56, y −2…19 (0x41f89e) | nie porównane |

Dłuższy o 27 px miecz zmieniłby każdą walkę i większość tras.
