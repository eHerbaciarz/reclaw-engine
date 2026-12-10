# Nowa fizyka „na kafelkach” (zamiast Box2D)

Cel: fizyka jak w CLAW.EXE z 1997 r. – wszystko porusza się po prostokątach
kafelków poziomu, bez Box2D. Mniej pamięci (PS2, Dreamcast, 3DS), mniej
liczenia, zachowanie bliższe oryginałowi. Robione etapami; na każdym etapie
gra działa, a przełącznik w config.xml wybiera starą albo nową fizykę.

## Przełącznik

`config.xml` (na PS2: `save\config.xml`), sekcja `<GlobalOptions>`:

```xml
<PhysicsEngine>tiles</PhysicsEngine>   <!-- box2d = stara fizyka (domyślnie) -->
<RecordInput>1</RecordInput>           <!-- nagrywanie przycisków dla testera -->
```

Brak wpisu = `box2d`. Na PC tester może też wybrać fizykę zmienną
środowiskową `RECLAW_PHYSICS=tiles` (bez ruszania config.xml).

## Etapy

| Etap | Co | Stan |
|---|---|---|
| 1 | Kafelki poziomu poza Box2D: pełne, jednostronne (platformy), śmiertelne. Każde ciało po kroku Box2D przesuwane po kafelkach (najpierw w bok, potem w pionie); stopa na ziemi, stanie na platformie, kafelki śmierci, pocisk w ścianę, promienie (raycast wrogów) – z kafelków | zrobione, do testu |
| 2a | Nieruchome aktory z samych czujników (skarby, zdrowie, warpy, wyzwalacze dźwięków) poza Box2D: lista prostokątów + siatka, co krok sprawdzane z ruchomymi ciałami, wywołania wyzwalaczy jak z kontaktów Box2D | zrobione, do testu |
| 2b | Wrogowie, pociski, skarby wypadające ze skrzyń, checkpointy bez Box2D | |
| 3 | Windy, ruchome i kruszące się platformy, trampoliny, beczki | |
| 4 | Liny i reszta | |
| 5 | Bossowie; Box2D znika z PS2/DC | |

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

Czujniki: dotknięcie jak w Box2D (rdzenie kształtów bliżej niż obie „skóry”;
koło liczone dokładnie), sprawdzane na początku kroku, tak jak Box2D szuka
nowych kontaktów – na tej samej drodze Clawa punkty i chwile zebrania skarbów
są identyczne jak z czujnikami w Box2D. `RECLAW_TILE_SENSORS=0` (tester) –
sam etap 1.

Fixture w Box2D (z kształtem, proxy i węzłem drzewa) to szacunkowo ~250 B,
więc na PS2 to ok. 0,5–0,8 MB mniej na poziom i o połowę mniejsze drzewo
kolizji (mniej liczenia w każdym kroku).

## Tester (u mnie, na Linuksie)

```bash
scripts/physics_test.py --game /tmp/rt              # wszystkie tests/physics/*.txt
scripts/physics_test.py --game /tmp/rt --only 07_   # jeden test
scripts/physics_test.py --game /tmp/rt --replay rec_L2_1.txt   # nagranie MK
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
