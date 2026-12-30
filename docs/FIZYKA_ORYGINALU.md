# Fizyka i zachowanie oryginału (CLAW.EXE)

Wartości odczytane z kodu oryginalnego CLAW.EXE (MK dostarczył plik do analizy;
plik nie jest w repozytorium). Adresy dotyczą tej wersji pliku. Jednostki:
piksele, milisekundy.

## Ruch kapitana (wdrożone, `GlobalOptions::originalMovement`, domyślnie włączone)

| Co | Oryginał | Stary OpenClaw | Gdzie w CLAW.EXE |
|---|---|---|---|
| Chód | 225 px/s | 337 px/s (4,5 m/s) | 0x417d.. (stan 0x18), `0xe1` |
| Rozpęd | po 1,5 s biegu w jedną stronę po ziemi: 285 px/s (animacja ×0,9) | brak | licznik `[0x45] = 0x5dc` |
| Czas gry | prędkości liczone w ms czasu rzeczywistego (timeGetTime), krok najwyżej 18 ms, ułamki pikseli przenoszone – 225 px/s to dokładnie 225 px/s | | 0x46cfe0, 0x403c30, 0x421f90 |
| Szybkość nóg | czasy klatek animacji × współczynnik obiektu (+0x1d8 Pazura = animacja +0x38): chód 1,0, po rozpędzie 0,9, kocimiętka 0,8 | | 0x4c8550 |
| Kocimiętka | 300 px/s (animacja ×0,8) | 5,5 m/s | `DAT_00532d34 == 0x26bc` |
| W powietrzu | zawsze 225 px/s | jak na ziemi | 0x41cb8f |
| Grawitacja | 2250 px/s² | 9,8 × 4 × 75 = 2940 px/s² | `0x40a19400` (double 2250) |
| Najszybszy spadek | 1000 px/s | 1050 px/s | 0x416ee0, `FUN_00421de0(1000.0)` |
| Skok | najmniej 45 px; trzymany do 250 ms rośnie o 0,58 px/ms (145 px) | stałe 8,8 m/s do 155 px | 0x41ca10 |
| Skok po rozpędzie | 0,68 px/ms (170 px) | – | 0x41cb09 |
| Skok z kocimiętką (biała/czerwona myszka) | 0,78 px/ms (195 px), jak kod „Super Jump” | 205 px | 0x41cad3 |
| Kod „Super Jump” | 0,78 px/ms (195 px) | – | `DAT_00535938` |
| Kształt skoku | prędkość liczona co klatkę tak, by przy grawitacji 2250 dojść dokładnie do wierzchołka (`sqrt(2·g·h)`): wolnieje ku górze | stała prędkość, potem ucięcie | 0x422070 |

## Drabiny (wdrożone)

Wspinanie 200 px/s, z kocimiętką 250 px/s (0x41d0..; stary OpenClaw: 375 px/s).

Na szczycie drabiny kapitan staje na niej; „w górę” nic już nie robi (patrzy w górę).
W ReClaw puszczał się dalej w górę, skakał, spadał na drabinę i tak w kółko.

## Kocimiętka a miecz (wdrożone)

Miecz zadaje 5 (w kucki 2), z kocimiętką 10 (w kucki 4) – podwójnie, a nie zabija
jednym ciosem jak w starym OpenClaw (100). W ReClaw: obrażenia ×2.

## Śmierć (wdrożone)

- `CLAW_SPIKEDEATH` – tylko w kafelku śmierci (kolce, woda, smoła, lawa); po animacji traci się życie.
- `CLAW_FALLDEATH` (stan 5004) obejmuje też opcję „Koniec życia”. CrazyHook 1.4.5.4
  (`custom_player.lua`, `c_exe.lua`) wywołuje z `KillClaw()` funkcję gry `0x418bd0`.
  Gra ustawia `ObjectV.TimeDelay` na 750 ms. Gdy licznik dojdzie do zera,
  logika wykonuje cały bieżący krok (`0x4ca0f0`, `0x4c9746`).
- Spadek zaczyna się od prędkości 0, przyspieszenie wynosi 2250 px/s², limit prędkości
  to 1000 px/s. W każdym kroku `0x41d670` dwukrotnie przelicza przesunięcie na całe
  piksele ze wspólną resztą. Pierwszy wynik przesuwa postać, drugi powiększony o 1
  trafia do licznika. Dopiero gdy licznik przekroczy 800, gra odejmuje życie.
- Kamera pozostaje w miejscu do zapisania klatki. W `0x46e0d0` przesłona zamyka się
  przez 1250 ms wokół punktu 30 px przed postacią i 55 px niżej. Jeśli punkt wypada
  poza ekranem, gra przesuwa go 32 px w głąb obrazu od przekroczonej krawędzi.
  Otwarcie trwa 1000 ms, ze środkiem 32 px nad punktem odrodzenia.
- Testy silnika są w `tests/physics/37_fall_death_l1.txt` i `tests/physics/08_death_tile_l2.txt`.

## Otwarcie poziomu (wdrożone)

`CFaderMgr`, efekt 0, tryb 1 (0x4936a0, wołany przy starcie poziomu z 0x47ca40):
wałek o średnicy 100 px jedzie od lewej krawędzi do prawej przez 1,5 s, z dźwiękiem
`GAME_FLAGWAVE`. Na wałku zwinięty obraz samego poziomu (ciemniejszy ku brzegom),
za wałkiem czarno. Menu używa trybu 3 (dwa wałki od środka, papier `STATES/ROLLER`).

## Krawędzie (wdrożone)

Kapitan miał okrągłe stopy (koło Box2D) i ześlizgiwał się z każdej krawędzi, gdy
środek minął jej brzeg. Teraz płaska podeszwa ze ściętymi rogami – stoi, dopóki
stopy są na ziemi.

## Noszenie i rzut (wdrożone)

- Podniesienie: obiekt z flagą „do podniesienia”, przed kapitanem (±20 px),
  do 64 px, stopy na podobnej wysokości (±20 px), kapitan na ziemi (0x41fa90).
- Z ciężarem (`CLAW_LIFTWALK`, 0x41a160): 30 px/s, bez skoku. Zejście z krawędzi
  puszcza ciężar – leci dalej poziomo 225 px/s.
- Rzut (0x41c5b0, 0x41c640): trzymanie przycisku do 3 s nabija siłę 0–100
  (`siła = czas·100/3000`); w tym czasie kapitan stoi. Obiekt dostaje siłę
  (vtable +0x9c) i leci (+0xa0, 0x441130): poziomo 200 + 3·siła px/s,
  w górę 600 + 2·siła px/s, grawitacja obiektów 2000 px/s² (0x4082e0).
  Krótki rzut ok. 120–150 px, pełny ok. 400–450 px.
- Rzut i upuszczenie zaczynają się tam, gdzie Claw trzyma obiekt: 10 px za jego
  środkiem (w zamachu 14 px za i 5 niżej, 0x441970), nie przed nim.
- Upuszczenie (vtable +0xb0): Claw trafiony (0x41e8a2), wchodzi na drabinę itd.
  Beczka (0x471810) spada i wybucha na podłodze, wróg (0x441a20) spada i po 1 s
  wraca do zwykłego zachowania.
- Beczka rzucona wybucha tylko, gdy stanie na podłodze (0x4717d0). Nie ma
  prostokąta ataku, więc wrogów w locie nie dotyka (odczytane z kodu, do
  potwierdzenia w grze).
- Wybuch beczki (0x440f90, 0x471680): animacja EXPLODE 13 × 60 ms, cios przy
  trzeciej klatce, czyli 120 ms po trafieniu. Zasięg to prostokąt tej klatki
  (−41..50, −39..68), obrażenia 20, trafiona beczka zapala się od razu i każda
  liczy swój czas. Rząd na poziomie 1 (x 3774–4007, co 44–49 px): sięga tylko
  do sąsiedniej.
- Przeciwnicy też dają się podnosić (cecha od urodzenia, 0x434dd0), gdy nie
  atakują, nie skaczą, nie są martwi ani rzuceni (0x44e880). Rzucony leci jak
  beczka (0x44f650 → 0x441130) i rani swoimi obrażeniami wrogów po drodze. Na
  podłodze (0x44f390) odbija się dwa razy z 1/3 prędkości (0x440e50), staje na
  0,5 s, traci 4 zdrowia (0x4051b0) i ginie albo wstaje; przez 1,5 s nie da się
  go znów podnieść. Bez podłogi przez 2 s znika, łup zostaje (0x44f670).
- Zdrowie oficera i żołnierza: 3 na poziomie 1, dalej 7 (0x464ef7, 0x48e273).
  W ReClaw wszyscy wrogowie i miecz mają ×2, więc 6 / 14, rzut 8, beczka 40.

## Kameleony i tygrysy (wdrożone)

- Kameleon (CChameleon, 0x422850–0x423220): przy wyborze ruchu 1/3 szansy na
  zniknięcie (alfa −10 co 5 ms), 0–1,5 s niewidoczny, pojawia się w losowym
  miejscu ścieżki (nie tam, gdzie kapitan), 1 s przerwy. Język: 10 obrażeń.
- Tygrys (CTigerGuard, 0x497e30–0x499430): decyzja co 1,25–2 s: 40% skok-cios
  (strike3: 0,5 s przysiad, 300 px/s, 20 obrażeń), 40% seria 2–4 cięć
  (strike1, 15), 20% salto w przód (250 px/s, ok. 100 px) i cięcie; salto w tył
  odsuwa. Blok (BLOCK, 0,25 s): 40% ciosów kapitana z przodu, nie częściej niż
  co 0,5 s. Po trafieniu od razu kontra (50% cięcia, 50% skok). Zdrowie 15
  (w ReClaw ×2 jak miecz: 30).

## Klejnot bossa (wdrożone)

Po śmierci bossa (0x40eac0) powstaje `EndLevelGem` w miejscu bossa i leci do
punktu zapisanego w obiekcie bossa w pliku poziomu (pola SpeedX/SpeedY, np.
Raux: 23935,3800). Grawitacja 100 px/s², prędkość startowa najmniejsza, jaka
pozwala dolecieć (0x43e2e0). Po dotarciu zostaje w miejscu jako zwykły klejnot;
w locie nie można go podnieść.

## Do zrobienia

- **Bossowie, poziom 13–14 (tygrysy, kameleony)** – jeszcze nie analizowane.

## Narzędzie testowe

`RECLAW_AUTOPLAY=skrypt.txt ./openclaw` (tylko komputer) – skrypt wejścia
i zapis ruchu kapitana; opis komend w `OpenClaw/Engine/Util/Autoplay.cpp`.

## Nagranie MK 27.11 (oryginał i ReClaw obok siebie, to samo wejście)

Przesunięcie kamery mierzone korelacją fazową co 10 klatek (skala okien sprawdzona odległością świeczek – identyczna):

| | oryginał | ReClaw |
|---|---|---|
| chód | 261–274 px/s | 221–227 px/s |
| po rozpędzie | 321 px/s | 281–288 px/s |
| wspinaczka | 241 px/s | 201 px/s |
| klatki świeczek | ~104 ms (GAME_CYCLE100) | 150 ms → poprawione na 100 |

ReClaw zgadza się z liczbami z kodu (225 / 285 / 200), oryginał na tym PC rusza się ~16% szybciej niż wynika z kodu (rozwiązane 22.12: ułamek piksela liczony podwójnie, `docs/DEKOMPILACJA.md`). Animacje oryginału idą w normalnym tempie (świeczki 100 ms), więc to nie przyspieszony zegar. Wcześniejsze nagranie dało to samo (258 / 333 px/s).
