# Nowa fizyka „na kafelkach” (zamiast Box2D)

Cel: fizyka jak w CLAW.EXE z 1997 r. – wszystko porusza się po prostokątach
kafelków poziomu, bez Box2D. Mniej pamięci (PS2, Dreamcast, 3DS), mniej
liczenia, zachowanie bliższe oryginałowi. Robione etapami; na każdym etapie
gra działa, a przełącznik w config.xml wybiera starą albo nową fizykę.

## Przełącznik

`config.xml` (na PS2: `save\config.xml`), sekcja `<GlobalOptions>`:

```xml
<PhysicsEngine>tiles5</PhysicsEngine>   <!-- domyślnie od 23.12; box2d-old = stara fizyka, do porównań -->
<RecordInput>1</RecordInput>           <!-- nagrywanie przycisków dla testera -->
```

Brak wpisu = `tiles5`; samo `box2d` (ze starych plików) też. Na PC tester może też wybrać fizykę zmienną
środowiskową `RECLAW_PHYSICS=tiles` (bez ruszania config.xml).

## Etapy

| Etap | Co | Stan |
|---|---|---|
| 1 | Kafelki poziomu poza Box2D: pełne, jednostronne (platformy), śmiertelne. Każde ciało po kroku Box2D przesuwane po kafelkach (najpierw w bok, potem w pionie); stopa na ziemi, stanie na platformie, kafelki śmierci, pocisk w ścianę, promienie (raycast wrogów) – z kafelków | zrobione, do testu |
| 2a | Nieruchome aktory z samych czujników (skarby, zdrowie, warpy, wyzwalacze dźwięków) poza Box2D: lista prostokątów + siatka, co krok sprawdzane z ruchomymi ciałami, wywołania wyzwalaczy jak z kontaktów Box2D | zrobione, do testu |
| 2b | Czujniki ruchomych ciał poza Box2D: strefa trafienia wroga, zasięgi ataku (wręcz, z daleka, kucając, nurkowanie), aury obrażeń, wyzwalacze skarbów wypadających ze skrzyń i z wrogów; kapsuła wroga (3 fixture) → jedno pudełko | zrobione, do testu |
| 2c | **Eksperymentalny, `<PhysicsEngine>tiles2</PhysicsEngine>`**: ciała wrogów i wypadających skarbów bez fixture w Box2D (Box2D liczy już tylko ich ruch); ich pudełko zatrzymują kafelki i platformy (windy, kołki, szczyty drabin), platformy je wiozą | zrobione, do testu |
| 2d | **Eksperymentalny, `<PhysicsEngine>tiles3</PhysicsEngine>`** (= `tiles2` + 2d): skrzynie, beczki, pociski (kule, magia, dynamit, pociski wrogów) i strefy obrażeń (cios mieczem, wybuch) bez fixture w Box2D; ich czujniki sprawdzane z innymi czujnikami i ciałami bez fixture; skrzynie stoją na skrzyniach, dynamit odbija się i hamuje jak w Box2D | zrobione, do testu |
| 2e | **Eksperymentalny, `<PhysicsEngine>tiles4</PhysicsEngine>`** (= `tiles3` + 2e): Claw bez fixture w Box2D. Jego fixture (głowa, podeszwa, tułów, czujnik stóp) to dołączone części – spotykają czujniki, pociski, drabiny i fixture śmierci jak w Box2D; platformy, na których stoi, idą przez gałąź „one-way ground” listenera (windy go wiozą i ruszają, kruszące się / przełączane kołki, trampoliny, taśmy, szczyty drabin; przechodzenie przez szczyt drabiny przy schodzeniu) | zrobione, do testu |
| 2f, część 1 | **Eksperymentalny, `<PhysicsEngine>tiles5</PhysicsEngine>`** (= `tiles4` + 2f/1): żadne ruchome ciało nie ma już fixture (resztki – flagi checkpointów, końce lin, ruchome wyzwalacze, czujnik liny Clawa – to dołączone części); krok Box2D zastąpiony własnym całkowaniem każdego ciała osobno (grawitacja, siły, tłumienie, limit przesunięcia, usypianie) – bez solvera kontaktów, wysp i TOI | zrobione, do testu |
| 2f, część 2 | **Build bez Box2D** (CMake `RECLAW_NO_BOX2D`, na PS2 włączony): nie budują się Dynamics Box2D (ciała, kontakty, solver, wyspy, stawy) ani drzewo kolizji / TOI. `OpenClaw/Engine/Physics/NoBox2D` ma ciała, fixture i świat z nazwami i zachowaniem Box2D dla tego, czego używa `tiles5` (masa, usypianie, ruch, pudełka fixture, wyszukiwanie po obszarze w siatce komórek, promienie przez kształty). Zostają z Box2D tylko Common/ i kształty (Collision/Shapes, b2Collision, b2Distance). Taki build zawsze działa w `tiles5` | zrobione, do testu (PS2) |
| 2g | **Dreamcast bez Box2D** (jak PS2, PSP i Wii); Switch: `make NO_BOX2D=1` (domyślnie wyłączone); mniej szukania platform i ciał przy czujnikach | zrobione, do testu (DC buduje się w CI) |
| 2h | **Stojące ciała (skrzynie, wrogowie) bez szukania podłoża co krok** (tylko build bez Box2D): wynik z poprzedniego kroku, dopóki pozycja, prędkość, kształt, platformy i ciała obok są takie same; przy windach zawsze pełne liczenie | zrobione, do testu |
| dalej | Switch, Vita, 3DS, PS3, PC i reszta portów bez Box2D, gdy MK zatwierdzi `tiles5`; potem usunięcie starej ścieżki Box2D z kodu | |

Drabiny i „łata” na szczycie drabiny zostają na razie w Box2D (jest ich mało).
PC i pozostałe porty zostają na Box2D, dopóki MK nie zatwierdzi nowej fizyki.

## Jak działa etap 1

- `OpenClaw/Engine/Physics/TileWorld.*` – prostokąty kafelków w pikselach
  i siatka 256×256 px do wyszukiwania (jedna tablica, bez małych alokacji).
- `ClawPhysics::ResolveTiles()` – przed krokiem Box2D zapamiętuje, gdzie
  było każde ruchome ciało; po kroku przesuwa je od tamtego miejsca do
  miejsca z Box2D, zatrzymując na kafelkach: najpierw w poziomie (pełne
  i śmiertelne), potem w pionie (pełne, śmiertelne, a platformy tylko od
  góry, gdy stopa była nad nimi – do 2 px poniżej wierzchu jeszcze łapie).
  Zatrzymana składowa prędkości = 0. Ciało stoi 0,375 px nad kafelkiem,
  tak jak w Box2D (jego „skóra” wielokąta) – pozycje zgadzają się co do
  dziesiątej części piksela.
- To, czego dotyka ciało, zastępuje kontakty Box2D: czujnik stopy na pełnym
  / śmiertelnym kafelku i stanie na platformie (`OnBeginFootContact` /
  `OnEndFootContact`), kafelek śmierci (`DamageType_DeathTile`), pocisk
  (`OnCollidedWithSolidTile`, sprawdzany po całej drodze w tym kroku).
- `VRayCast` = Box2D + kafelki (najbliższe trafienie).

Pomiar (Linux, pierwszy krok poziomu):

| Poziom | Box2D: ciała / fixture | Kafelki: ciała / fixture + prostokąty |
|---|---|---|
| 1 | 946 / 4177 | 917 / 1815 + 2362 (109 KB z siatką) |
| 2 | 1198 / 4930 | 886 / 2113 + 2817 (107 KB) |
| 3 | 1166 / 6099 | 1046 / 2523 + 3576 (122 KB) |

Etap 2a (poziom 1 / 2 / 3): ciała Box2D 917 → 383, 886 → 312, 1046 → 499;
fixture 1815 → 813, 2113 → 980, 2523 → 1456; aktorów-czujników 534 / 574 / 547
(ok. 1000–1130 prostokątów, kilkanaście KB).

Etap 2b (poziom 1 / 2 / 3): fixture 813 → 485, 980 → 528, 1456 → 903;
czujników przy ruchomych ciałach 220 / 306 / 373. Walka z oficerem na poziomie 1:
wejścia w zasięgi ataku w tych samych krokach, ta sama śmierć i upadek, ten sam
skarb co z Box2D. `RECLAW_TILE_ATTACHED=0` (tester) – bez etapu 2b.

Wywołania gry dla tych czujników (wyzwalacze, pociski, zasięgi wrogów, aury)
idą przez `ReclawDispatchSensorContact` w `PhysicsContactListener.cpp` – te
same gałęzie i ta sama kolejność co w listenerze Box2D.

Testy: losowe ziarna z adresów pamięci i zegara (`srand`) w przebiegu testera
są stałe (`Autoplay::Srand`) – inaczej każda zmiana układu pamięci zmieniała
losowe ciosy Clawa i nie dało się porównywać przebiegów.

Czujniki: dotknięcie jak w Box2D (rdzenie kształtów bliżej niż obie „skóry”;
koło liczone dokładnie), sprawdzane na początku kroku, tak jak Box2D szuka
nowych kontaktów – na tej samej drodze Clawa punkty i chwile zebrania skarbów
są identyczne jak z czujnikami w Box2D. `RECLAW_TILE_SENSORS=0` (tester) –
sam etap 1.

## Ile to odchudza (pamięć fizyki na poziom)

Pomiar (Linux 64-bit, linia `Physics memory` w logu, pierwszy krok poziomu):
Box2D = wszystko, co Box2D zaalokował + jego świat (stos 100 KB);
kafelki = prostokąty kafelków, czujniki, siatki.

| Poziom | Box2D (stara) | etap 1 | etap 2a | etap 2b (Box2D + kafelki/czujniki) |
|---|---|---|---|---|
| 1 | 2127 KB | 959 + 101 | 491 + 186 | 369 + 198 = 567 KB |
| 2 | 2367 KB | 1215 + 99 | 539 + 218 | 441 + 242 = 683 KB |
| 3 | 2711 KB | 1351 + 138 | 783 + 256 | 555 + 280 = 835 KB |
| 4 | 2503 KB | 1543 + 70 | 815 + 198 | 699 + 222 = 921 KB |

Czyli 3–4× mniej: 1,5–1,9 MB mniej na PC. PS2 jest 32-bitowe (wskaźniki
o połowę mniejsze), więc liczby są tam ok. 1/3 mniejsze, ale dochodzi
rezerwa drzewa kolizji: w trybie `box2d` 576 KB zajęte od startu gry,
w `tiles` oddawane (drzewo 4096 węzłów, 144 KB). Na PS2 to razem
ok. 1,4–1,7 MB z ~26 MB sterty – linia `Physics memory` w emulogu pokaże
dokładnie.

Etap 2c (`tiles2`): Box2D poziom 1 / 2 / 3 / 4: 369 → 369, 441 → 353, 555 → 523,
699 → 571 KB; fixture 485 → 431, 528 → 455, 903 → 813, 1045 → 956. Wszystkie
testy (bieg, drabina, kolce, walka z oficerem) identyczne z `tiles` (0,0 px).

Etap 2d (`tiles3`): Box2D poziom 1 / 2 / 3 / 4: 369 → 321, 353 → 337, 523 → 523,
571 → 555 KB; fixture na poziomie 1 431 → 295. Testy identyczne z `tiles2`
(walki, strzelanie pistoletem po poziomie 1: te same punkty); dynamit
(test 14) teraz jak w `box2d` – w `tiles`/`tiles2` zatrzymywał się na
podłodze w miejscu zamiast odbić.

Etap 2e (`tiles4`): wszystkie testy jak w `tiles3` (poziom 3: jedna próbka
16 px dalej; drabina 0,1 px). Nowy test 15 (poziom 2, Claw zrzucany na windy
i kołki): windy poziome i pionowe w granicach 2,4 px od `tiles3`, kołek
przełączany znika tak samo. Pamięci prawie nie zmienia (Claw to 4 fixture) –
to krok pod 2f, w którym Box2D przestaje być potrzebny.

Etap 2f, część 1 (`tiles5`): wszystkie 15 testów identyczne z `tiles4`
(0,0 px). Na poziomie 2 w Box2D zostały już tylko ciała statyczne
i kinematyczne (kołki, windy, szczyty drabin, drabiny, armaty, dźwięki) –
312 ciał, 350 fixture; ruchome ciała nie mają żadnego. Zostaje część 2:
te ciała na własne listy i wycięcie Box2D z buildu.

Etap 2f, część 2 (bez Box2D): wszystkie 15 testów identyczne z `tiles5`
z Box2D (0,0 px; tester `--game2 /tmp/rt2 --modes tiles5,tiles5@2`). Kod:
PC x86-64 o 129 KB mniej, PS2 o 44 KB. Pamięć fizyki (PC, poziom 1 / 2 / 3 / 4):
Box2D 321 / 337 / 523 / 555 KB → ciała i fixture 137 / 144 / 283 / 303 KB
(nie ma już m.in. 100 KB stosu świata Box2D i jego bloków pamięci).

Co jeszcze zostało w Box2D (poziom 2: 441 KB): świat ze stosem (~100 KB),
drabiny, windy, kołki, armaty, checkpointy, skrzynie, beczki, ciała wrogów
i pocisków, Claw. Etap 2c (ciała wrogów, skrzyń, beczek, pocisków) zabrałby
z tego ok. 100–150 KB na PC (na PS2 mniej); cały Box2D – jeszcze ok. 80 KB
kodu na PS2 i stos świata.

Fixture w Box2D (z kształtem, proxy i węzłem drzewa) to szacunkowo ~250 B,
więc na PS2 to ok. 0,5–0,8 MB mniej na poziom i o połowę mniejsze drzewo
kolizji (mniej liczenia w każdym kroku).

## Porównanie Box2D i buildu bez Box2D (23.12, PC, 34 testy)

Pamięć fizyki: 4–6 razy mniej (poziom 1: 1775 → 340 KB, 2: 2351 → 378 KB, 9: 4409 → 914 KB).
Czas kroku nie zawsze mniejszy (µs, pojedyncze przebiegi, ta sama maszyna):

| Test | Box2D | bez Box2D przed 2g | bez Box2D po 2g |
|---|---|---|---|
| 03, poziom 2 | 111–117 | 260–280 | 246 |
| 05, poziom 4 | 536–537 | 360–439 | 333 |
| 18, Wolvington (6) | 398–444 | 845–964 | 834 |
| 20, Marrow (10) | 353–376 | 585–606 | 541 |

Najwięcej zabierało `ResolveTileBody` dla stojących ciał (16–41 % kroku, zależnie od poziomu):
grawitacja co krok rusza ciało, zanim zatrzyma je podłoga, więc w buildzie bez Box2D prawie nic
nie zasypia. Etap 2h pamięta dla nich wynik, osobno dla kroków 16 i 17 ms (64 B na ciało).
Krok po 2h (osobna seria pomiarów, bez pamięci → z pamięcią): poziom 2 264 → 183–200 µs,
poziom 4 325 → 252–281, Wolvington 826 → 587–631, Marrow 637 → 502–567.

Sprawdzone: 34 testy i przegląd 14 poziomów, logi z pamięcią i bez niej identyczne. Tester:
`RECLAW_REST=0` wyłącza pamięć, `RECLAW_REST=2` liczy obie wersje i zgłasza różnice
(linia `[rest] kept … looked up … wrong 0`).

Po 2g logi wszystkich 34 testów są identyczne jak przed 2g.
Test 23 (Omar) różni się od Box2D, bo teleport wstawia Clawa w windę; zjazd windą
w zwykłej grze (test 24) działa.

## Tester (u mnie, na Linuksie)

```bash
scripts/physics_test.py --game /tmp/rt              # wszystkie tests/physics/*.txt
scripts/physics_test.py --game /tmp/rt --only 07_   # jeden test
scripts/physics_test.py --game /tmp/rt --replay rec_L2_1.txt   # nagranie MK
scripts/physics_test.py --game /tmp/rt --modes tiles-a0,tiles  # bez / z etapem 2b
```

Każdy skrypt idzie dwa razy (Box2D i kafelki), bez okna i dźwięku, 3 kroki
logiki na klatkę bez czekania na zegar (`RECLAW_FAST=1`).
Wynik: rozjazd ścieżek Clawa (px), różnice stanu (ziemia, skok), błędy.
Przebiegi są powtarzalne: ta sama fizyka dwa razy = 0,0 px różnicy.

Skrypty (`Autoplay.cpp`): `level N`, `waitplay` (start liczenia kroków po
odsłonięciu poziomu), `@N polecenie` (w kroku N), `down/up/tap KLAWISZ`,
`pad down/up PRZYCISK`, `pad axis OŚ wartość`, `log MS`, `watch NAZWA`,
`cmd …` (konsola: teleport, invulnerable…), `@N pos X Y` (porównanie
z nagraniem), `quit`.

## Przejścia całych poziomów i ich naprawianie (`scripts/routes.py`)

`tests/routes/*.txt` – poziomy 1–14 od startu do końca (na 2, 4, 6, 8, 10, 12, 13, 14 z bossem
i klejnotem). To naciśnięcia w stałych krokach, więc każda zmiana ruchu Clawa
je psuje. Obok leży plik `.path`: gdzie był Claw, gdy przejście ostatnio działało.

```bash
scripts/routes.py --game /tmp/rt check        # które przejścia działają (ok. 5 min)
scripts/routes.py --game /tmp/rt fix          # naprawia zepsute (2–5 min na poziom)
scripts/routes.py --game /tmp/rt fix l04      # tylko jedno
scripts/routes.py --game /tmp/rt find 9       # nowe przejście, od startu do końca
```

`fix` prowadzi Clawa wzdłuż `.path`: trzyma migawki działającej gry (polecenie
`fork` w `Autoplay.cpp`, tylko Linux), z każdej próbuje starych naciśnięć,
potem przesuniętych, potem własnych, i idzie dalej od najlepszej. Z bossem
walczy od nowa. Zapisuje dopiero to, co przeszło od startu w zwykłym przebiegu.
`find` nie ma ścieżki: zrzuca mapę poziomu (polecenie `map`), liczy, skąd dokąd
da się dojść, doskoczyć i zejść, i szuka drogi tak samo. Gdy utknie, podaje
miejsce – pomaga `--via X,Y` albo dalszy ciąg z pliku `--keep` (`--go-on`).
Potrzebny build na Linuksa bez Box2D (`-DRECLAW_NO_BOX2D=ON`).
Gra działa wtedy bez dźwięków (`RECLAW_NO_SOUNDS=1`): walki z bossami zaczynają się
po ich kwestiach, więc z innym CLAW.REZ (bez dźwięków) wychodziłyby inaczej.
Zaczyna też zawsze od nowej gry i nie zapisuje postępu (`RECLAW_NO_SAVES=1`): punkty,
życia i dynamit z poprzedniego testu zmieniały następny.

## Nagrywanie przycisków (MK)

`<RecordInput>1</RecordInput>` – w każdym poziomie gra zapisuje naciśnięcia
klawiszy i przycisków pada z numerem kroku logiki, a co sekundę pozycję
Clawa. Start liczenia: koniec odsłaniania poziomu (wałek); przyciski
wciśnięte wcześniej idą jako krok 0.

- PC i inne: `save/rec_L<poziom>_<n>.txt`.
- PS2: tylko w logu (`[rec] …` w `emulog.txt` PCSX2) – wyciąga je
  `scripts/rec_from_log.py emulog.txt`.

Odtworzenie nagrania u mnie pokazuje, gdzie Claw rozjeżdża się z tym, co
było u MK (linia `summary: … max off … px, first >1 px at step …`), i czy
nowa fizyka robi to samo co stara.
