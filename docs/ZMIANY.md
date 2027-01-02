# Zmiany w claw-experimental (do przetestowania)

Lista tego, co jest w `claw-experimental`, a czego nie ma jeszcze w `claw-main-test`.
MK wybiera, co przechodzi dalej. Wybrane zmiany trafiają do `claw-main-test`
(cherry-pick po numerach commitów), a po sprawdzeniu, czy nic się nie zepsuło,
do `claw-main`.

Oznaczenia: **[wspólne]** – zmienia grę na wszystkich platformach;
**[PC]** – Windows / macOS; **[PS2/DC]** – tylko PS2 i Dreamcast (reszta platform
bez zmian); **[Android]** – tylko Android; **[skrypty]** – tylko skrypty testowe, gra bez zmian.

### Osobna gałąź testowa `perf/low-memory-05` • 1.01.2027

Punktem wyjścia jest `claw-main` (`52298725`). Poniższe zmiany czekają na wybór i test na konsolach.

- [ ] **[wspólne]** `36988d72` - [kampania](KONWERTER.md) uwzględnia krawędź przy drabinie na poziomie 3, tworzy łamliwe deski przed strażnikami na poziomie 5 i zachowuje położenie czujnika przycisku armaty Gabriela na poziomie 8. Kontrola pozycji w `tests/check_campaign_floor.py`.
- [ ] **[PSP]** `b514c212`, `9eb2af2a`, `cc219bec` - bezpośredni odczyt plików własnych plansz, dekodowanie części głosów w buforze wejściowym i zachowanie dźwięku tła mapy w rezerwie 208 KiB. [Test przeprawy w CAFTA Part 13](KONWERTER.md) sprawdza czas odczytu WAV i przestoje.
- [ ] **[PSP]** `ac7ad59c`, `5f5fabfc`, `756491c4` - przy braku pamięci silnik usuwa starsze dźwięki z pamięci podręcznej i ponawia alokację. Przed tworzeniem przeciwników przez Lua sprawdza zapas na stercie. Przy wczytywaniu map ze skryptami rezerwuje 208 KiB na długie dźwięki.
- [ ] **[wspólne]** `c072db6e`, `5f049780` - poprawione ustawianie przeciwników nad drabiną i w zasadzkach na własnych mapach. Miecz trafia obiekty Lua według zasięgu ciosu. Punkty kontrolne własnej mapy nie nadpisują kampanii.
- [ ] **[skrypty]** - profil `psp1000large` (25%) dla dużych plansz z Lua. Kampania nadal korzysta domyślnie z 33%. Test `tests/check_cafta13.py` sprawdza logi startu i prób przy zdarzeniach planszy.
- [ ] **[PSP]** `f908c27b` - komunikaty w grze korzystają z załadowanej czcionki konsoli. Wyświetlenie tekstu z Lua przy pierwszej zasadzce i klątwie w CAFTA Part 13 już nie powoduje braku pamięci w próbach na PPSSPP. Czytnik obrazów Lua akceptuje dodatkowe zera w numerach klatek.
- [ ] **[wspólne/PSP]** `35f1f41e` - obsługa niestandardowych warstw WWD i dodatkowa próba znalezienia podłoża do 256 pikseli poniżej przeciwnika na własnych planszach. Port PSP włącza Lua przy zachowaniu dynamicznego tworzenia dekoracji i monet. [Wyniki testów](KONWERTER.md).
- [ ] **[skrypty]** `70add129` - pakowanie CIA wybiera bannertool dla architektury maszyny budującej. Prefiks `[3ds]` pozwala sprawdzić osobno port 3DS.
- [ ] **[wspólne]** `acd313ed` - silnik zwalnia dane WWD własnej planszy podczas wczytywania. Słabsze konsole czytają WWD porcjami i oszczędzają pamięć na powtarzalnych kafelkach. Na portach z małą pamięcią bez Lua wybrane dekoracje i monety pojawiają się w pobliżu gracza. [CAFTA Part 13](KONWERTER.md) wystartowała na emulowanej PSP-1000. Pozostały błędy CustomLogic, podłoża i tła.
- [ ] **[skrypty]** `d6ecd4f7` - [konwerter](KONWERTER.md) ma osobny profil PSP-1000 z większą szczegółowością oraz opcjonalne menu eksperymentalne dla WWD. Skrypt pakowania dzieli obrazy pomocy w pauzie na mniejsze części. Oba profile PSP-1000, PS2 i Old 3DS przeszły test startu 14/14. CAFTA Part 13 wystartowała z błędami na emulowanej PSP z 64 MB, a PSP-1000 odrzuciła plik.
- [ ] **[wspólne]** `e010bad1` - silnik odczytuje rozmiary logiczne pomniejszonych grafik PID, uwzględnia je przy rysowaniu kafelków i lin oraz wybiera miks mono 11 025 Hz na PSP, PS2 i Dreamcast dla oznaczonych archiwów.
- [ ] **[skrypty]** `ebf289f7` - [konwerter danych](KONWERTER.md) z oknem i wierszem poleceń, profilami konsol, obsługą plansz własnych i kontrolą wpisów REZ. Na emulowanej PSP-1000 z MPG wystartowało 14/14 poziomów. Z FFmpeg na 9 i 13 zabrakło pamięci.
- [ ] **[wspólne]** `6833769d` — na portach z ograniczoną pamięcią silnik tworzy zwykłe monety w pobliżu gracza i wlicza wszystkie do sumy skarbów. Pozostawia dotychczasową obsługę łupów, plansz własnych, wyścigów, trybów bossów i portów z zapisem stanu. Mniejsze partie XML ograniczają chwilowe alokacje. Brak pamięci przy tworzeniu aktora przerywa ładowanie.
- [ ] **[3DS]** `6833769d` — Old 3DS włącza profil oszczędny. Oba modele wcześniej zwalniają dane planszy i surowe obrazy, współdzielą zestawy klatek, ograniczają wczytywanie dźwięków na zapas i tworzą podstrony pauzy po wejściu.
- [ ] **[PSP/PS2]** `6833769d` — klatki lin mają przycięte pasy z marginesami, z zachowaniem rozmiaru logicznego i pozycji. Test `tests/low_memory.cpp` sprawdza odtworzenie obrazu, odbicie i granice aktywacji monet.
- [ ] **[skrypty]** `407fc514` — osobne paczki porównawcze `-mpg` dla PSP i PS2. Zawierają dekoder MPG bez obsługi MP4 i AVI. Standardowe kompilacje nadal korzystają z FFmpeg.
- [ ] **[wspólne]** `ee69b0c3` — po błędzie odczytu wymaganego szablonu obiektu na portach z ograniczoną pamięcią silnik zapisuje log i kończy proces przed użyciem nieprawidłowego iteratora. Test klatek sprawdza wyniki także w trybie Release.
- [ ] **[3DS]** `c7e50ca4` — przy ograniczonym budżecie pamięci profil Old 3DS przeznacza 53 MiB na pulę liniową, zwalniając 3 MiB dla zwykłej sterty. Pozwala to odczytać obraz sterowania w pomocy na poziomie 13. New 3DS zachowuje 56 MiB w puli liniowej.

**Próby uruchomienia** na emulatorach, po 14 plansz z pominięciem menu głównego. Dla `6833769d` Old 3DS i New 3DS (3DSX z DSP) oraz domyślny PSP osiągnęły 14/14. PS2 osiągnęło 12/14 (brak pamięci na 9 i 13), a Dreamcast 13/14 (na 13 świat ruszył z błędem pamięci przy ładowaniu dźwięku). Dla `407fc514` PS2 z MPG osiągnęło 14/14. PSP-1000 osiągnęło 0/14 w obu wariantach. Do sprawdzenia na sprzęcie pozostają czasy klatek, przechodzenie między planszami, pauza, śmierć, punkty kontrolne, komplet skarbów i wygląd animacji lin.

**Dodatkowe próby.** W Azaharze na Old 3DS po zmianie `c7e50ca4` na 14/14 plansz zadziałały start, pomoc i powrót do gry. Sprawdzono także ekran grafiki na poziomie 13 na obu modelach. Po zmianie powiększenia ze 100% na 90% na Old 3DS minimum wolnej pamięci liniowej wyniosło 4595 KiB. W PPSSPP po poprawce `ee69b0c3` na PSP-1000 poziom 10 zatrzymał się po błędzie szablonu obiektu bez zgłoszenia błędnego dostępu do pamięci. Na domyślnym PSP poziomy 10 i 13 wystartowały.

---

**24.12: całe `claw-experimental` (do 8d2e67b6) przeszło na polecenie MK do `claw-main`**, razem z fizyką bez Box2D
(tiles5) jako domyślną. Na `claw-main` są ukryte: Opcje → Poziom trudności (zostaje zapisany w `port_settings.txt`),
Multiplayer, tryby eksperymentalne i Rozdzielczość. Wiersze `[ ]` niżej dalej czekają na test.

Status: `[ ]` do testu · `[x]` przetestowane, do claw-main-test · `[-]` odrzucone

## Synchronizacja gałęzi (29.12)

- Doki (poziom 7): definicja windy, wierzchołki drabin i testy tras (`5dfa9b5`, `7dfaa5d`).
- Old 3DS (issue #4): adaptacyjny podział pamięci, mniejszy cache i dźwięki na żądanie; artefakty symboli ELF/map. Do potwierdzenia na sprzęcie (`28355a16`).

## Rozgrywka (zgodność z oryginałem) [wspólne]

| Status | Zmiana | Commity |
|---|---|---|
| [ ] | [wspólne] LaRaux broni się przed serią ciosów: odskok, podskok albo przeskok nad Clawem losowany co 100 ms przez cały cios Clawa (było: tylko gdy początek ciosu trafił w takt zegara, ok. 1 na 6 ciosów, więc ginął bez reakcji) | b394263d |
| [ ] | [wspólne] Katherine i Marrow bronią się przed serią ciosów jak LaRaux: salto Katherine (20 %) oraz odskok / podskok Marrowa (20 / 40 %) losowane co 100 ms przez cały cios Clawa, nie tylko w jego pierwszej klatce | 4952f903 |
| [ ] | [wspólne] Połysk klejnotu po bossie leci razem z klejnotem (zostawał w powietrzu w połowie drogi) | 8cfb2c74 |
| [ ] | [wspólne] Kolce znów widać, jak się wysuwają (poziomy 3, 4, 12, 13, 14; raniły, choć były narysowane schowane – błąd od c2aebd99); piły na poziomie 9 chowają się, gdy nie kręcą; powtarzane klatki gejzerów lawy mają właściwy obrazek | 29c1d69e |
| [ ] | [wspólne] Klejnot po bossie nie ginie już na kolcach, nad którymi leci (Black Marsh, Captain Claw and the Petrified Forest, Wanted Claw: poziomu nie dało się skończyć) | 14604447 |
| [ ] | [wspólne] Własne poziomy: pęknięcie, sople, dynamit i macki Aquatisa działają na każdym poziomie, nie tylko na 12 (Blackout v2.0, RocaEscape, Tropical Docks at Morning: boss był nie do pokonania) | 14604447 |
| [ ] | [wspólne] Własne poziomy: bossowie i obiekty z innych poziomów mają własne kolory (Aquatis był kolorowym szumem, LaRaux miał złe barwy) | 14604447 |
| [ ] | [wspólne] Wywalenia gry: po śmierci Marrow papuga i ruchome podłogi czytały jego zwolnioną pamięć (także zwykły poziom 10); łup, którego gra nie umie zrobić (klątwa), jest pomijany (Blood Ravine, Prehistoric Cliffs, Skulls' Coast, Update Dog Women) | c610f35a |
| [ ] | [wspólne] Własne poziomy: LaRaux, Katherine i Wolvington walczą też bez `BossStager` (40 poziomów, stali nieruchomo), jak w CLAW.EXE (0x53b0f8). Przy kilku bossach w poziomie śmierć jednego nie zatrzymuje reszty, a klejnot leci do miejsca swojego bossa (38 poziomów) | dace88f0 |
| [ ] | [wspólne] Własne poziomy: piraci Gabriela skaczą przy jego miejscu, a sople Aquatisa spadają na jego głowę, gdy boss stoi gdzie indziej niż na poziomach 8 i 12 | c610f35a |
| [ ] | [wspólne] Własne poziomy z własnym folderem (np. `Custom\City in the Depth\` obok pliku .wwd, jak w CrazyHook; 53 z 640 poziomów): gra bierze z niego kafelki, obrazki, dźwięki, animacje i paletę – wcześniej ściany i podłogi były tam niewidzialne. Skrypty Lua (`LOGICS`), muzyka i ekran ładowania z folderu nie są używane | d9c9f7c2 |
| [ ] | [wspólne] Własne poziomy: kafelki „wypełnione kolorem” rysowane na każdej warstwie, nie tylko na tle i akcji (ok. 80 warstw, np. Adventure in Winter Land, Assassin) | 5920ed9b |
| [ ] | [wspólne] Własne poziomy: widać obiekty zrobione z kafelków poziomu (`ACTION`, `FRONT`, `BACK`) i z klatek Clawa – ściany, belki, zasłony tajnych przejść, windy; było ich niewidocznych ok. 59 tys. w prawie 100 poziomach (np. Wreckage, Haunted House, Climber). `BehindCandy` / `FrontCandy` pokazują klatkę wybraną w poziomie, a nie zawsze pierwszą | 8f79cefa |
| [ ] | [wspólne] Własne poziomy: teleport wielokrotnego użytku („smarts” ≠ 0; ok. 3000 w 640 poziomach) zostaje po użyciu, zamiast znikać; teleport bez celu widać i nic nie robi | 8f79cefa |
| [ ] | [wspólne] Własne poziomy: przedmioty jak w CLAW.EXE – działanie z logiki, ilość z obrazka. Jedzenie (ryba, mleko, owoce…) leczy do pełna, `LEVEL_GEM` jako `SpecialPowerup` kończy poziom (53 poziomy), `GAME_MAGICCLAW` daje 35 magii, skarb z dowolnym obrazkiem 100 punktów, dynamit tyle, ile podaje poziom, `GlitterlessPowerup` nie błyszczy, łup nr 61 to jedzenie za 20 zdrowia | 8f79cefa |
| [ ] | [wspólne] Własne poziomy: skrzynie, checkpointy i inne obiekty z warstwą (Z) poniżej zera są na miejscu – znikały w ponad 20 poziomach (np. Fim da Floresta, Adventurer, Danger City); słychać też kwestie Clawa (`CLAW_…`) przypisane do miejsc | c6d8c2a0 |
| [ ] | [wspólne] Ilości jak w CLAW.EXE, także na poziomach 1–14: mała sakiewka 5 kul (było 10), średnia 10 (było 15), naszyjnik 2500 punktów (było 10000) | 8841f217 |
| [ ] | [wspólne] Własne poziomy: jedzenie i inne przedmioty z obrazkiem spoza zwykłej gry (ryba, winogrona, grzyb, mleko…) działają jak w CLAW.EXE: jedzenie leczy do 100, skarb daje 100 punktów (ReClaw brał przypadkowy przedmiot); 122 z 623 poziomów paczki | — (oczekuje na commit) |
| [ ] | [wspólne] Własne poziomy: `GAME_MAGICCLAW` daje 35 magii (jak w CLAW.EXE), jest widoczny i podnosi się; klejnot poziomu (`LEVEL_GEM`) kończy poziom jak mapa | — (oczekuje na commit) |
| [ ] | [wspólne] Własne poziomy: obiekty ukryte przez autora mapy (kołki, dmuchawy, kamienie, taśmy) są niewidoczne, a odbite i odwrócone – odbite i odwrócone; kołki, kamienie i posągi mają obrazek z mapy, a nie z pożyczonego poziomu | — (oczekuje na commit) |
| [ ] | [wspólne] Własne poziomy: spadające stalaktyty (`Stalactite`) na każdym poziomie, z obrazkiem z mapy (43 poziomy); do tego `GooBubble`, `StandardElevator`, `SlidingElevator`, `GoldPowerup`, `CoinPowerup`, `SuperPowerup`, `EndLevelGem` | — (oczekuje na commit) |
| [ ] | [wspólne] Własne poziomy: ozdoby, których obrazki nie zaczynają się od numeru 1 (chwasty i druga pochodnia poziomu 4, czaszka poziomu 1), są widoczne | — (oczekuje na commit) |
| [ ] | [wspólne] Własne poziomy: uszkodzony plik .WWD daje komunikat i powrót do menu, zamiast zamykać grę; działają też pliki .WWD bez kompresji | — (oczekuje na commit) |
| [ ] | [wspólne] Poziom 13: wodospady płyną (`AniCycleNormal` to w CLAW.EXE ta sama animacja co `AniCycle`; w ReClaw stały) | — (oczekuje na commit) |
| [ ] | [wspólne] Zasięg zbierania jak w CLAW.EXE: skarby, teleporty, wzmocnienia i życia zbiera się z większej odległości (pole o 6 px szersze z każdej strony, 10 px w górę, 2 w dół; Claw sięga 45 px nad środek, było ok. 20); zdrowie, amunicja, magia i kawałek mapy – sama grafika, ale też z większym zasięgiem Clawa. Np. monety nad słupami na poziomie 1 (z kocimiętką) były nie do zdobycia, a teleport z ukrytego pokoju wymagał rozbiegu | 2f7fef74 |
| [ ] | [wspólne] Ciosy trafiają w całą grafikę skrzyni (56 × 56 px), jak w CLAW.EXE; było 40 px od dołu. Skrzynie zatopione do połowy w pomoście (np. poziom 7, x 7165 i 8324) były nie do rozbicia, a skrzynek na półce z x 4273–4453 na poziomie 7 nie dało się zbić od dołu w skoku z kocimiętką. Test fizyki 37 | e2167d87 |
| [ ] | [skrypty] Przejście poziomu 7 ze **wszystkimi** skarbami za jednym razem: 715 z 715 leżących i 228 z 228 ze skrzyń i wrogów, razem z krainą bonusową i pokojem z koroną, do końca poziomu (`tests/treasure/l07_docks`); `find_route.py`: windy na torze, mewy, rzędy znikających półek, skrzynie od dołu, kilka monet jednym skokiem, liczenie czasu kocimiętki. Trasa 14 (Omar) dostrojona po zmianie ciosów w skrzynie | 59bf88a4 |
| [ ] | [skrypty] Przejście poziomu 1 ze **wszystkimi** skarbami za jednym razem: 437 z 437 leżących i 181 z 181 ze skrzyń i wrogów, do kawałka mapy (`tests/treasure/l01_la_roca`, bez teleportów, z pomocą nieśmiertelności); `find_route.py` zna skrzynie, wrogów, kocimiętkę i kolejność podaną z ręki. Test fizyki 36 (zasięg zbierania) | 2f7fef74 |
| [ ] | [skrypty] Trasy 3, 8, 10, 13 (obie) i 14 (Tygrysy) dostrojone do nowego zasięgu zbierania (teleport do bossa łapie Clawa trochę wcześniej); `routes.py find --boss`: szuka samej walki od podanego kroku; nowe liczby skarbów w trasach 2–6 (poziom 5: komplet 352 z 352). W grze bez zmian | 6cea12f4 |
| [ ] | [PC] Własne poziomy ze skryptami Lua (CrazyHook, CAFTA) – pierwsza wersja interpretera: obiekty `CustomLogic` działają, z grafikami z folderu poziomu. `!CHPrisonCellDemo` i początek CAFTA Part 13 działają; ze 42 poziomów ze skryptami w paczce wczytują się wszystkie, 13 bez błędów skryptów przez pierwsze 8 s. Bez `ffi`, własnych dźwięków i animacji oraz bez zapisu stanu na takich poziomach. Czego brakuje, pisze log (`Lua:`) | da922fec |
| [ ] | [PC] Poziomy ze skryptami Lua: platforma jadąca w ścianę nie wciska w nią Clawa (zwykłe poziomy bez zmian) | da922fec |
| [ ] | [wspólne] Własne poziomy: kafle z maską kolizji (typ 3 w WWD) – Paradise Cove, Wood Castle v2.0 i Le Port de Coolness się wczytują, a Arcana, CAFTA Part 13 i The Poisonous Caves mają właściwe kolizje dalszych kafli. Sama maska jest na razie prostokątem, więc skosy są schodkiem | fa9ab223 |
| [ ] | [wspólne] Własne poziomy: armata Gabriela bez Gabriela (Fortress Assault) nie wywala gry; [Linux / macOS / Switch] długość danych WWD czytana bez sumy kontrolnej | fa9ab223 |
| [ ] | [wspólne] Własne poziomy: Crabs Island nie wywala gry przy wczytywaniu (opisy kafli z liczbami spoza zakresu int); szukanie pliku w pustym folderze CLAW.REZ nie wywala gry (np. REZ bez dźwięków) | bbd6d3c |
| [ ] | [wspólne] Własne poziomy: `Shake` (drżenie ekranu) na każdej planszy, nie tylko 12, także gdy strefa jest linią; dźwięk tylko na planszy 12, jak w CLAW.EXE. `Flare` bez ostrzeżenia w logu (sam obrazek) | bbd6d3c |
| [ ] | [wspólne] **Domyślna fizyka bez Box2D (`tiles5`) na każdej platformie**, także przy starym `save\config.xml` z wpisem `box2d`; stara fizyka do porównań: `<PhysicsEngine>box2d-old</PhysicsEngine>`. Adventurer i Assassin przestają być za wolne | 5ef27a49 |
| [ ] | [wspólne] Własne poziomy: brakujące obiekty jak w CLAW.EXE – `StopElevator` (winda stoi, dopóki stoi na niej Claw), `CrumblingPegNoRespawn` (półka nie wraca po śmierci), `OneTimeStartSteppingStone`, `BreakPlank` na każdym poziomie | 33394898 |
| [ ] | [wspólne] Zamykanie gry nie wywala się już czasem na zwalnianiu obrazków | 15164339 |
| [ ] | [skrypty] custom-levels-test.bat: automatyczny test wszystkich własnych poziomów z folderu CUSTOM (wczytanie, 15 s gry, meta), wyniki w logs\custom-levels\wyniki.csv | 15164339 |
| [ ] | [wspólne] Własne poziomy: nieznany obiekt, łup, kafel, teleport bez celu, zły kolor tła albo Marrow bez papugi nie zamykają już gry – poziom rusza bez tego jednego elementu (ze 150 poziomów MK działało 100, teraz 148) | 3bcc1373 |
| [ ] | [wspólne] Własne poziomy: koniec poziomu (mapa / flaga) nie odlatuje już tam, gdzie spada klejnot bossa, i działa z dowolnym obrazkiem (Creep Diving, Fight with Le Rauxe Clones, Ladders); śmierć Clawa w TRC3 i Xmas with Claw nie wywala gry | 3bcc1373 |
| [ ] | [wspólne] Rząd beczek wybucha jak w CLAW.EXE: każda ma własny zapłon od trafienia (ok. 0,13 s), więc trafiony w środku idzie w obie strony naraz (czekały na siebie w kolejce); w starej i nowej fizyce tak samo. Zastępuje „Beczki detonują falami” | 550ee3c2 |
| [ ] | [wspólne] Wybuch beczki jak w CLAW.EXE: Claw traci 20 (było 50), wrogowie 40 (podwójnie, jak ich zdrowie); wybuch sięga wyżej, ale krócej na boki | 550ee3c2 |
| [ ] | [wspólne] Rzucona beczka wybucha dopiero na podłodze: od ściany spada, obok wroga przelatuje i trafia go wybuch; upuszczona (Claw trafiony, wchodzi na drabinę) spada i wybucha, zamiast leżeć | 550ee3c2 |
| [ ] | [wspólne] Rzucony wróg jak w CLAW.EXE: odbija się dwa razy, leży pół sekundy i traci 8 zdrowia; na poziomie 1 oficerowie i żołnierze giną, dalej wstają i giną przy drugim rzucie; po drodze rani innych wrogów (20) i leci dalej; upuszczony rusza po sekundzie | 550ee3c2 |
| [ ] | [wspólne] Rzut zaczyna się znad głowy Clawa, a nie 35 px przed nim – krótki rzut spada ok. 50 px bliżej | 550ee3c2 |
| [ ] | [skrypty] Przejście poziomu 4 (l04) dostrojone: inny losowy cios w walce z Katherine; testy fizyki 34 i 35 (rząd beczek, rzut oficerem). W grze bez zmian | 550ee3c2 |
| [ ] | [wspólne] Zdrowie oficerów i żołnierzy z CLAW.EXE (×2): poziom 1 – 6 (było 10), poziom 2 – 14 (było 20); miecz i pistolet zabijają tyloma trafieniami co wcześniej | 550ee3c2 |
| [ ] | [wspólne] Cios mieczem w przycisk armaty Gabriela nie przepada: gra czasem brała nowy cios za poprzedni (pamiętała go po adresie w pamięci) i go ignorowała; to samo dotyczyło innych obszarów, które reagują na znikające obiekty | 1f1958d9 |
| [ ] | [wspólne] Wczytywanie plików XML z ASSETS.ZIP nie czyta już pamięci za końcem pliku | 1f1958d9 |
| [ ] | [wspólne] Mercat (poziomy 11 i 12) rusza się i atakuje jak w CLAW.EXE: 1–2 s namysłu, potem zawsze trójząb, gdy widzi Clawa, także z bliska; cios tylko zza przeszkody, chodzenie i cztery postawy bez Clawa w pobliżu; trójząb leci 400 px/s (było 525); pociski z pistoletu blokuje w 25 % na 11 i 50 % na 12 (było 15 %) | 987bf745 |
| [ ] | [wspólne] Wróg trafiony w trakcie odskoku ląduje na podłodze, zamiast zawisnąć kilkanaście pikseli nad nią; syrena trafiona w trakcie namysłu zaczyna go od nowa | 987bf745 |
| [ ] | [skrypty] Przejście poziomu 11 dostrojone do nowego Mercata, `l09_start_to_map` do pułapek z CLAW.EXE (ma też plik `.path`). W grze bez zmian | 987bf745 |
| [ ] | [wspólne] Syreny (poziomy 11 i 12) śpiewają jak w CLAW.EXE: cztery nuty co 0,3 s, potem co najmniej 4 s przerwy (śpiewały prawie bez przerwy); widzą Clawa z 500 px i czasem do niego podchodzą, po ziemi chodzą między śpiewami | c2ae7db4 |
| [ ] | [wspólne] Rzezimieszki (poziomy 3 i 4) jak w CLAW.EXE: chodzą 120 px/s z właściwą animacją, stoją z czterema animacjami, rzucają nożem, gdy tylko widzą Clawa, co 1,5 s (na poziomie 3 co 2 s), nóż leci 400 px/s (było 750) | c2ae7db4 |
| [ ] | [wspólne] Złodzieje (poziomy 3 i 4) jak w CLAW.EXE: strzała co 1,5 s, 400 px/s (było 750), w miejscu, gdy widzą Clawa, bez niego chodzą i stoją jak w oryginale | c2ae7db4 |
| [ ] | [wspólne] Red Tail (poziom 13) sam podchodzi i walczy z bliska jak w CLAW.EXE: strefy odległości były przesunięte o jedną, więc przy Clawie w kółko ruszał i stawał, zamiast kopać i robić wślizgi; skoki w dół i w górę trwają tyle co w oryginale | 05764113 |
| [ ] | [wspólne] Marrow (poziom 10) chodzi po swojej półce i sam wybiera ruchy jak w CLAW.EXE: nóż z bliska, kroki w przód i w tył, uskoki przed ciosem, strzał co 1–4 s i tylko, gdy widzi Clawa (strzelał co 1,5 s bez przerwy) | 05764113 |
| [ ] | [wspólne] Aquatis (poziom 12) bije tylko z 200 px (bił powietrze z drugiego końca areny) | 05764113 |
| [ ] | [wspólne] Gabriel (poziom 8): rozkaz do armaty i bomby pół sekundy później, jak w CLAW.EXE; piraci wybiegają zza niego i zeskakują na pokład, zamiast pojawiać się na dole; trafienie z jego armaty zabiera zdrowie po całym okrzyku | 05764113 |
| [ ] | [wspólne] Omar (poziom 14) jak w CLAW.EXE: za pierścieniem tylko stoi, strzela dopiero na górnej półce (średnio co 3 s), nie bije wręcz, dotknięcie go zabiera 30, pierścienia 1 (było 10); na półce rani go tylko cios z bliska, strzały i czary blokuje | 05764113 |
| [ ] | [wspólne] Oficerowie i żołnierze chodzą już 800 px w bok i 600 px w pionie od Clawa, jak w CLAW.EXE (było 600 i 400) – pierwszy oficer na poziomie 1 nie stoi zamrożony, aż Claw wejdzie po drabinie | 687f1c7b |
| [ ] | [wspólne] Strzałki i kule ognia ze ścian (poziomy 9, 10, 13, 14) jak w CLAW.EXE: każda ma swoją szybkość i przerwę zapisaną w poziomie (było wszędzie to samo), kule ognia zabierają 5 (było 10) | c2aebd99 |
| [ ] | [wspólne] Kolce i piły chodzą według zegara z CLAW.EXE; piła zabiera 10 (było 5), ma dłuższy cykl i rani tylko, gdy się kręci | c2aebd99 |
| [ ] | [wspólne] Armaty na wieżach i czaszki: kula co 3 s, 500 px/s i 10 obrażeń jak w CLAW.EXE (było co 1–2 s, szybciej i 20); kule szczurów i armaty Gabriela też 500 px/s i 10 | c2aebd99 |
| [ ] | [wspólne] Poziom 14: gejzery i paszcze lawy wybuchają bez przerw i ranią w prostokątach z CLAW.EXE, ręka rzuca kilka kul pod rząd stałym łukiem i sama nie rani | c2aebd99 |
| [ ] | [wspólne] Niedźwiedzie (poziomy 7, 8, 13) łapią Clawa jak w CLAW.EXE: uścisk do 3 s, 1 zdrowia co 0,1 s, dziesięć naciśnięć dowolnych przycisków uwalnia | 687f1c7b |
| [ ] | [wspólne] Strażnicy miejscy, piraci Red Taila, Hak i niedźwiedzie podejmują decyzje z CLAW.EXE: krok w tył, krok naprzód, podchodzenie do Clawa, odskok przed jego ciosem (strażnicy, piraci, Mercaty i syreny z poziomu 12), przerwy między ciosami; zasięg ciosów z CLAW.EXE | 687f1c7b |
| [ ] | [wspólne] Tempo ataków jak w CLAW.EXE: Mercat czeka 1–2 s między atakami (bił prawie trzy razy za często), kameleon po ciosie znika, krab pustelnik chowa się w muszli, rzezimieszek czasem rzuca nożem z bliska, złodziej i PegLeg strzelają rzadziej, PegLeg odsuwa się przewrotem od Clawa, zamiast turlać się tam i z powrotem | 687f1c7b |
| [ ] | [wspólne] Skarby ze skrzynek, posągów i wrogów lecą jak w CLAW.EXE: wyższy łuk (grawitacja 800 px/s²), pojedyncze skrzynki wyrzucają prosto w górę, stosy i wrogowie w losową stronę, kilka skarbów wachlarzem; cztery lądowania z dźwiękiem odbicia, każde z o połowę mniejszą prędkością | 687f1c7b |
| [ ] | [wspólne] Stosy skrzynek mają zawartość i wysokość z CLAW.EXE: jedna skrzynka na każdy wpisany skarb (50 z 222 stosów było innych, np. poziomy 6, 8, 9, 13) | 687f1c7b |
| [ ] | [wspólne] Tryb „Pojedynek VS”: split screen, pistolety, ruchoma szczelina w murze nad lawą i kolcami, zwycięstwo do 3 rund; pozycja Multiplayer dostępna w menu | 7320242 |
| [ ] | [wspólne] Lokalny tryb bitwy: dwa Klawy na jednej planszy w split screenie, obrażenia PvP i respawn do utraty żyć | 7320242 |
| [ ] | [wspólne] Podzielony ekran (pojedynek, bitwa, wyścig): pad 1 steruje graczem 1 i kamera 1 go śledzi, pad 2 i kamera 2 – gracza 2 (oba pady ruszały graczem 2, obie kamery pokazywały gracza 2) | 634fab40 |
| [ ] | [wspólne] Podzielony ekran: po pauzie kamera gracza 1 nie ucieka w bok; w polskiej wersji bitwy „Życia” zamiast napisu cyrylicą | 634fab40 |
| [ ] | [wspólne] Pad 1 odłączony i podłączony w trakcie gry wraca do gracza 1 (sterował graczem 2); bez PS3, gdzie pady są czytane osobno | 634fab40 |
| [ ] | [wspólne] Polowanie na skarby: testowa plansza La Roca, 90 sekund, wspólne pickupy i osobne wyniki graczy | 5dfa9b5 |
| [ ] | [wspólne] Berek i Złota korona na podzielonym ekranie. Pokoje z wyborem spośród 12 trybów, wspólnymi wynikami i przejściami etapów. [Zasady online](INTERNET.md) | 14df3a5 |
| [ ] | [wspólne] Wyścig internetowy dla dwóch graczy z kodem pokoju, startem gospodarza i pomiarem opóźnienia do serwera. [Konfiguracja](INTERNET.md) | 14df3a5, a40cfad |
| [ ] | [wspólne] Gorąca bomba – przekaż bombę przez kontakt przed upływem 30 sekund. Wspólny łup – zbierzcie 20 skarbów w 90 sekund na La Roca. | 14df3a5 |
| [ ] | [wspólne] Kampania i Boss Rush dla dwóch graczy, 3 wspólne odrodzenia na etap, czas całej serii | 14df3a5 |
| [ ] | [wspólne] Król wzgórza: strefa na testowej planszy La Roca, czas kontroli, limit 90 sekund | 5dfa9b5 |
| [ ] | [wspólne] Przetrwanie: lokalny split screen, wybór poziomu, 2 dodatkowe życia i zwycięstwo po odpadnięciu rywala | 5dfa9b5 |
| [ ] | [wspólne] Doki: osobny typ windy, poprawione wierzchołki drabin i scenariusze kontroli dojścia | 5dfa9b5, 7dfaa5d |
| [ ] | Ruch, drabiny, śmierć i otwarcie poziomu jak w oryginale; własne poziomy | 4c21e6f |
| [ ] | Kocimiętka i drabina jak w oryginale | d0b512f |
| [ ] | Noszenie i rzucanie beczek; beczka obraca się nad głową i kręci w locie | db08b6c, ce0b6b0 |
| [ ] | Beczka przy podnoszeniu jak w oryginale (w przysiadzie pionowo przed piersią, z rękami w górze na boku nad głową); w locie mniejszy prostokąt kolizji – nie wybucha już o belkę pod sufitem | 155708c5 |
| [ ] | Zamach przy rzucie beczki: przy przytrzymanym przycisku rzutu Claw odchyla się do tyłu (frame044), beczka idzie za rękami | 7d8a4ecd |
| [ ] | Wczytywanie poziomu ~1,3 s krótsze (pasek rysowany najwyżej co 50 ms zamiast ~100 razy z czekaniem na odświeżenie ekranu); w reclaw.log czasy etapów „Level N loaded in …” | 80ac6e4f |
| [ ] | Wałek: obraz na nim to kopia ekranu – przy pełnym ekranie nie jest już pomniejszony (też efekt śmierci / teleportu); w czasie wałka poziom stoi (pochodnie, przeciwnicy i Claw ruszają po odsłonięciu) | 8cbaf7d7 |
| [ ] | [wspólne] Ekran tytułowy: mapa z logo leży na teksturze mapy (tło menu bez czaszki) zamiast na czarnym tle, z przezroczystymi postrzępionymi brzegami i cieniem; wałki rozwijają się na całą szerokość ekranu (16:9 i inne), nie tylko na 4:3, i bez czarnej przerwy przechodzą w menu. Wałek menu też na całą szerokość (po „Koniec gry” dalej z czerni). Bez PS2 / DC / PSP | 93e77439 |
| [ ] | [wspólne] Ekran tytułowy i menu: pod wałkami i obok nich jest czarne tło – przy rozwijaniu, zwijaniu i ponownym rozwijaniu menu; tekstura mapy pojawia się dopiero tam, gdzie wałek już ją odsłonił (poprawka do 93e77439). Boki ekranu tytułowego (16:9) mają jasność tła mapy z logo i przechodzą w nie bez widocznej krawędzi. Bez PS2 / DC / PSP | f48b8b46 |
| [ ] | [wspólne] Śmierć na kolcach jak w CLAW.EXE: gdy kółko zaczyna się zamykać, Claw zostaje na ostatniej klatce (wracał do pierwszej); pierwsza klatka jest 24 px niżej – w kolcach, a nie nad nimi. PS2 / PSP rysują poziom pod kółkiem na żywo, więc tam poza może się jeszcze zmienić | f8d5c062 |
| [ ] | [wspólne] Przesunięcia klatek zapisane w plikach .ANI (ReClaw ich nie czytał): zamach mieczem 22 px do przodu, magia 20 i 8 px, balansowanie na krawędzi 18 px, a także wybuch dynamitu, armaty wieżowe i odrzut szczura z armatą. Zmienia się tylko rysowanie, nie zasięg ciosów | f8d5c062 |
| [ ] | [wspólne] Napis „Gra została zapisana” („Your game has been saved”) przy fladze z zapisem (z czaszką), jak w CLAW.EXE: białe litery u góry, 5 s czasu gry (pauza go wstrzymuje). Zwykłe flagi bez napisu | 0e7b98d2 |
| [ ] | [wspólne] Po użyciu kodu flaga z czaszką nie zapisuje gry i pokazuje „Gra nie została zapisana, bo oszukujesz!”, jak w CLAW.EXE. Liczą się: nieśmiertelność, nieskończona amunicja, skok bez ograniczeń, pełne zdrowie, pełna amunicja, dodatkowe życie – do powrotu do menu głównego. Nie liczą się: samo wpisanie kodu, tryb specjalny, tryby eksperymentalne. Odrodzenie przy fladze działa, a przejście poziomu dalej się zapisuje | 9132cf64 |
| [ ] | [wspólne] Skrzynki od razu na swoim miejscu, jak w CLAW.EXE: stos co 40 px (było 60 i spadały przy otwieraniu etapu), pojedyncze na wysokości z poziomu (stały 3–9 px za nisko). Górne spadają tylko po rozbiciu dolnej, z jednym odbiciem | 2ac276cb |
| [ ] | [wspólne] Brakujące obrazki: najwyższy szczebel drabiny na poziomie 14 (Claw wyglądał, jakby stał w powietrzu), tam też 41 ścian skalnych w tle, gongi i posągi kotów; na poziomie 4 pięć roślin | 54a65aad |
| [ ] | [wspólne] Sprężynujące paprocie (poziomy 4 i 13) od początku leżą rozłożone, jak w CLAW.EXE; przez pierwsze 2 s miały złą, zwiniętą klatkę | 8e2b1e09 |
| [ ] | [wspólne] Wałek na początku etapu i kółko przy śmierci / teleporcie: poziom nie jest już pomniejszony w lewym górnym rogu, gdy gra rysuje w skali innej niż 1 bez własnego obrazu (Switch, Vita, okno na PC) – skala była czytana dopiero po przełączeniu na nową teksturę, a ta zaczyna od 1. Wałek ma też 100 px poziomu, a nie 100 px ekranu | 34b1d4b4 |
| [ ] | Beczka: chód z nią 60 px/s (było 30); nie drga przy chodzeniu; obraca się z Clawem; przy zamachu Claw może się obrócić; po 3 s zamachu rzuca sam; odbija się od sufitu (wybucha na podłodze, ścianie, przeciwniku) | 7eae3520 |
| [ ] | Plany tła i pierwszego planu w tym samym miejscu co w oryginale (paralaksa liczona od środka ekranu; pierwszy plan był 60 px niżej, tło przesunięte) | e43cd4ae |
| [ ] | Skok nie rośnie już przy ścianie: Claw nie wskakuje na półkę na poziomie 1, na którą w oryginale się nie da (szczyt 145 px); w powietrzu przy ścianie bez animacji chodu | 0a660266 |
| [ ] | Patrzenie w górę / w dół (góra, przysiad): kamera rusza po 1 s (było 1,5 s) i przesuwa się o 200 px (było 250); stare ustawienia z config.xml zamieniane same | 9a45ab3f |
| [ ] | Wrogowie na patrolu stoją na końcu ścieżki losowo 1–4,5 s (było zawsze ~4,5 s), więc oficerowie przy drabinie na poziomie 1 nie chodzą już w tym samym rytmie | 90f383e9 |
| [ ] | Podnoszenie wroga jak w oryginale: najpierw trzymany pionowo przed Clawem, potem w poprzek nad głową; rzucony leży na podłodze ~1,5 s (łup zostaje), zamiast odlatywać jak zabity mieczem | 0f15d783 |
| [ ] | Nowa fizyka „na kafelkach”, etap 1 (`docs/FIZYKA_KAFELKI.md`): kafelki poziomu (pełne, platformy, śmiertelne) poza Box2D, ciała przesuwane po nich po każdym kroku; włączana w config.xml `<PhysicsEngine>tiles</PhysicsEngine>` (domyślnie `box2d` – bez zmian). Poziomy 1–3: o 55–60 % mniej obiektów Box2D | 6075dae7, 1f7ea1bd, 65716c4a |
| [ ] | Nowa fizyka, etap 2a: skarby, zdrowie, warpy i wyzwalacze dźwięków poza Box2D (lista czujników); poziom 2: 886 → 312 ciał Box2D | 7f75e5a7 |
| [ ] | Nowa fizyka, etap 2b: czujniki wrogów (strefa trafienia, zasięgi ataku, aury) i wyzwalacze wypadających skarbów poza Box2D; kapsuła wroga = jedno pudełko; poziom 2: 980 → 528 fixture | dbda1cd4, 20160606 |
| [ ] | Pamięć fizyki w logu (`Physics memory`); w trybie `tiles` PS2/DC oddaje 576 KB rezerwy drzewa kolizji (zostaje 144 KB). Box2D → kafelki: poziom 2 2367 → 683 KB (PC) | dcd32d68 |
| [ ] | Nowa fizyka, etap 2c – eksperymentalny (`<PhysicsEngine>tiles2</PhysicsEngine>`): wrogowie i wypadające skarby bez fixture Box2D, zatrzymywani przez kafelki i platformy, wiezieni przez windy | a569c64d |
| [ ] | Nowa fizyka, etap 2d – eksperymentalny (`<PhysicsEngine>tiles3</PhysicsEngine>`): skrzynie, beczki, pociski i strefy ciosów/wybuchów bez fixture Box2D; dynamit odbija się jak w Box2D | f2301f22 |
| [ ] | Nowa fizyka, etap 2e – eksperymentalny (`<PhysicsEngine>tiles4</PhysicsEngine>`): Claw bez fixture Box2D – platformy, windy, kołki, trampoliny, drabiny i ich szczyty liczone przez nową fizykę | 1059f8e2 |
| [ ] | Nowa fizyka, etap 2f cz. 1 – eksperymentalny (`<PhysicsEngine>tiles5</PhysicsEngine>`): bez solvera Box2D – ruchome ciała bez fixture, ruch liczony własnym całkowaniem | bc2a65a3 |
| [ ] | Nowa fizyka, etap 2f cz. 2: build bez Box2D (CMake `RECLAW_NO_BOX2D`, PS2 włączony – zawsze `tiles5`); kod PS2 o 44 KB mniejszy, pamięć fizyki ok. 45–55 % mniejsza | da846dad |
| [ ] | [PS2/DC] Dreamcast bez Box2D (zawsze `tiles5`, jak PS2): ok. 5 razy mniej pamięci fizyki. Do sprawdzenia, czy się buduje i czy poziomy się wczytują | a5c63da5 |
| [ ] | [wspólne] Fizyka bez Box2D (`tiles5`) szybsza o ok. 1–24 % na PC, zależnie od poziomu; zachowanie bez zmian (34 testy, te same logi). Switch: `make NO_BOX2D=1` buduje bez Box2D (domyślnie z Box2D) | ca1e8eaf, a5c63da5 |
| [ ] | [wspólne] Fizyka bez Box2D: stojące skrzynie i wrogowie nie szukają podłoża co krok – krok fizyki o ok. 11–31 % krótszy na PC; zachowanie bez zmian (34 testy i 14 poziomów, te same logi) | fdaf0303 |
| [ ] | Szybsza fizyka kafelkowa (PC ok. 4–5×: poziom 1 2,1 → 0,45 ms/krok): ciała bez fixture szukane przez listy i siatki zamiast „każdy z każdym”; w linii `perf physics` czasy części kroku | 9847dcf6 |
| [ ] | PS2/DC: muzyka wraca – wyrenderowana na PC z CLAW.REZ gracza (`RECLAW_RENDER_MUSIC=<folder>`, μ-law 22 kHz mono, ok. 125 MB) i strumieniowana z dysku z `music/`; MAPLOOP.WAV (mapa skarbów) też strumieniem zamiast 650 KB w pamięci | 64a8d7ce |
| [ ] | Fizyka kafelkowa (tiles5 / build bez Box2D): winda jadąca w górę łapie Clawa (L14 Omar – wcześniej przelatywał); platformy jednokierunkowe i podłogi wypychają na wierzch ciało, które w nie „wpadło” jak w Box2D – skrzynie stoją na swoich miejscach zamiast spadać (L6, L7, L8, L10); wysokości postaci jak w Box2D (granice patroli) | 3d1abda3 |
| [ ] | Tester fizyki: testy bossów (L2–L14), przeciwników i skrzyń, przegląd wszystkich aktorów każdego poziomu (`tests/survey`, `survey_compare.py`) | 03840470 |
| [ ] | Skrypty: `Comparision-nobox.bat` – build Windows bez Box2D (paczka `reclaw-windows-nobox.zip` w `builds\reclaw-windows\nobox`) obok oryginału; `Comparision-newphysics.bat` z `tiles5` | 9f116b65 |
| [ ] | Bossowie – wstęp jak w oryginale (zmierzone w CLAW.EXE pod Wine): kamera jedzie do samego bossa, stałe przerwy (950 ms, kwestia bossa + 100 ms, 850 ms, kwestia Clawa + 300 ms), tytuł spada i odjeżdża jak w oryginale; LaRaux, Katherine i Wolvington walczą już w trakcie wstępu; Claw dostaje sterowanie po 10,6–14 s jak w oryginale (było do 3,6 s później); Claw staje na platformie jednokierunkowej tylko z góry | 808f6069 |
| [ ] | LaRaux decyduje jak w oryginale (CLAW.EXE `LS_HOME`): po każdej akcji losuje następną według odległości Clawa – blisko cios albo krok w tył, 100–150 px cios albo krok naprzód, 150–300 px marsz (58 px/s) albo przeskok, dalej szybki marsz (112 px/s); w tej samej walce co oryginał bije tyle samo czasu i rzadko daje się trafić | 93b9e6a6 |
| [ ] | LaRaux: reaguje na cios Clawa z bliska jak w oryginale (odskok w tył, podskok, przeskok), na końcu swojego terenu staje i czeka (min. 4 s), po każdym trafieniu od razu odpowiada ciosem; początek walki losowany jak w oryginale | 215c6134 |
| [ ] | Claw jak w oryginale (zmierzone klatka po klatce w CLAW.EXE pod Wine): chód 270 px/s, w powietrzu tyle samo (było 225); skok max 134 px (było 145), wznosi się równo i szybciej opada (ląduje 50 ms po oryginale, było 100–150 ms); po ciosie rusza dopiero po ostatniej klatce (było 100–150 ms za wcześnie) | 73086ea5 |
| [ ] | LaRaux i trafienia jak w oryginale: strefy wokół LaRaux mają 20 px wysokości (Claw w skoku jest poza nimi – LaRaux podbiega i czeka, aż wyląduje), krok w przód kończy 40–80 px od Clawa, krok, który wychodzi poza jego teren, nie startuje; trafiony Claw odjeżdża ~27 px od napastnika (150 ms); przeskok LaRaux nad Clawem rani (5) | 160eed51 |
| [ ] | LaRaux: cios rani w ostatniej klatce (283 ms po starcie, jak w oryginale; było 183 ms), dotknięcie LaRaux nie rani (w oryginale każde trafienie to 5 z ciosu, w ReClaw część trafień brała 10 z „aury” wroga); test walki bez nietykalności (tests/bossfight/l2.txt) | edc05350 |
| [ ] | Dotknięcie wroga nie rani Clawa (jak w oryginale; wcześniej żołnierze, oficerowie i inni ludzie zabierali 10 co 2 s przy zetknięciu w walce). Szczury, mewa i ryba na razie bez zmian – do sprawdzenia w oryginale | 11102b67 |
| [ ] | Oficer z poziomu 1 jak w oryginale (klasa wroga z CLAW.EXE): tnie, gdy tylko Claw jest w jego strefie (100 px w bok, 40 w górę/dół), inaczej chodzi tam i z powrotem po swoim terenie (120 px/s), na końcu terenu w połowie przypadków staje (co sekundę inna poza, po 4 s rusza); niski cios, gdy Claw kuca; teren z poziomu (MinX/MaxX); poza ekranem (~600 px) stoi; na starcie poziomu stoi | 20b1c0cc |
| [ ] | Oficer z poziomu 2 jak w oryginale (te same liczby co na poziomie 1); po trafieniu Claw jest nietykalny 845 ms jak w oryginale (było 500 ms – oficerowie i bossowie trafiali go częściej) | dbb80cc9 |
| [ ] | Żołnierz z poziomu 1 jak w oryginale: z bliska (80 px) uderza, inaczej strzela, gdy widzi Clawa na swojej wysokości (±50 px) – kula 500 px/s (było ~710), nie częściej niż co 0,5 s; gdy nie widzi – stoi, potem chodzi; poza ekranem stoi | 8bd2cc2e |
| [ ] | Żołnierz z poziomu 2 jak w oryginale, ze strzałem z przysiadu do kucającego Clawa; kucający Claw ma ciało jak w oryginale (od 10 px pod środkiem do stóp, było tylko 20 px przy stopach – niskie kule przelatywały nad nim; teraz pod niskim sufitem kucnie tylko przy ~45 px wolnego miejsca, w oryginale 50) | 4805d544 |
| [ ] | Szczury nie ranią dotykiem (jak w oryginale), bomba szczura zabiera 15 i leci 500 px/s (było 20 i ~675 px/s); mewa i ryba sprawdzone – zostają (ryba w oryginale rani dotykiem, mewa tylko dziobnięciem, po 10) | e35c939c, c6d9b56f |
| [ ] | Katherine jak w oryginale: z bliska (50 px) cofa się albo kopie, do 200 px co 100 ms 40 % bicz, 20 % salto nad Clawem (ląduje 200–400 px za nim), dalej podchodzi; salto też, gdy Claw zamachnie się na nią z bliska; w konsoli „godhits” (jak -GOD w CrazyHooku – Claw obrywa, ale życie wraca) do testów walk | fb93d51a |
| [ ] | Salto Katherine: ląduje wszędzie, gdzie jest podłoga (jak w oryginale), a nie tylko na jej ścieżce; Claw trafiony przez bossa w czasie intro może się ruszać (w oryginale od ok. 5 s); Claw nie zawiesza się w animacji obrażeń, gdy intro go trzyma | 8c16e278 |
| [ ] | Ruch jak w oryginale: cios wciśnięty w tej samej klatce co lewo/prawo, gdy Claw stoi, przepada – Claw po prostu rusza (sprawdzone w CLAW.EXE; cios klatkę później albo w biegu działa) | 3d3cdaf2 |
| [ ] | Katherine na start walki jak w oryginale: pierwszy bicz zaraz po wylądowaniu Clawa (było 1,5 s czekania i odejście w bok); między biczami stoi i co 100 ms decyduje od nowa – bicz co ok. 0,7 s (było: animacja bicza kręciła się dalej, bicz co ok. 1 s); salta w walkach znowu się zdarzają | 521a763d |
| [ ] | Tester: w logu obserwowanych obiektów numer klatki animacji (`fr=`) | 6fe67721 |
| [ ] | [skrypty] Buildy Windows w `builds\reclaw-windows-<nazwa>`: `-experimental` (stara fizyka Box2D, Comparision-main-experimental.bat) i `-nobox-newphysics` (build bez Box2D z GitHub Actions, nowa fizyka tiles5, Comparision-newphysics.bat); stare foldery przenoszone same; zapis ustawiany raz na 100 % (wszystkie poziomy i punkty kontrolne, każdy poziom trudności, gra ukończona, bossowie; ponownie: usuń `save\.zapis-100`) | ce84b757 |
| [ ] | [skrypty] Porównanie z oryginałem: okno ReClaw tej samej wielkości co okno oryginału (mierzone, przy każdym skalowaniu Windows; było na sztywno 765x574 – dobre tylko przy 150 %) | 09910358 |
| [ ] | [wspólne] Opcje > Język: przy jednej wersji danych gry „Język gry” pokazuje, jak dodać inną (CLAW.REZ i CLAW.FEC do `data\en\` itp.) – wcześniej przycisk nic nie robił | cfad75e7 |
| [ ] | [wspólne] Oficerowie: zablokowani przez ścianę / skrzynię tuż przed końcem trasy albo bez podłogi przed sobą zawracają (było: szli w miejscu w nieskończoność, jeden spadał z półki) – poziom 1, porównane z CLAW.EXE | 59ae69b0 |
| [ ] | [wspólne] Drabina: po wyjściu na górę z wciśniętą strzałką w górę Claw stoi (było: zapadał się kilka px i na chwilę znowu łapał drabinę) | 58a685ab |
| [ ] | [PC] Opcje > Grafika > Rozdzielczość (menu główne i menu pauzy): lista od 640x480 do 2560x1440 + Domyślna (z config.xml), działa od następnego uruchomienia, widok planszy ten sam | eb1d177a |
| [ ] | [PC] Rozdzielczość zmienia się od razu, bez wychodzenia z gry (w menu, w pauzie, w pełnym ekranie); konsola: `resolution 1024x768`, `fullscreen` | a9d91320 |
| [ ] | [PC] Poprawka: „Rozdzielczość” w Grafice nachodziła na „Pełny ekran” (w pauzie była pod „Powrót”) – teraz osobny wiersz nad „Pełny ekran” | 4e39bdeb |
| [ ] | [wspólne] Czcionka menu: „X” i cyfry mają taki sam czarny cień i kolor złota jak reszta liter (X odstawał, cyfry były jaśniejsze i bez cienia) – widać w Rozdzielczości i Wczytaj poziom | f85648c4 |
| [ ] | [PC] Lista rozdzielczości zależy od Proporcji: klasyczne – tylko 4:3, panoramiczne – tylko 16:9 (Domyślna zawsze) | c45adc5a |
| [ ] | [PC] Zmiana Proporcji przestawia rozdzielczość od razu na najbliższą z nowej listy (1024x768 ↔ 1366x768); Domyślna zostaje | 9a0bcc4c |
| [ ] | [PC] Pełny ekran pokrywa cały monitor: obraz był ucięty do starego rozmiaru okna w lewym górnym rogu (Windows) | 633576ba |
| [ ] | [wspólne] Omar: pułapki nie strzelają już przed napisem „Pokonaj Omara”. Poziomy 12 i 14 nie miały szczytów drabin – Claw spadał pod windą na dół sali, prosto pod miotacze ognia; teraz staje na drabinie przy wejściu do walki jak w oryginale. Na drabinach poziomów 12 i 14 można też stać na górze | 89241127 |
| [ ] | [wspólne] Liany: Spacja znów puszcza linę i Claw skacze (ze strzałką – w jej stronę); od skoku „jak w oryginale” nie dało się zeskoczyć z żadnej liany | 83e8a50e |
| [ ] | [wspólne] Skok: gdy na szczycie skoku stopy są kilka px pod krawędzią podłogi/liścia, Claw podciąga się na nią jak w oryginale (145 zamiast 134 px). Na liście w sali Katherine da się znów wskoczyć z podłogi | 1a837b7c |
| [ ] | [wspólne] Skok 145 px zamiast 134 (po rozpędzie 170, z kocimiętką 195) – tyle ma kod CLAW.EXE; podciąganie na krawędź na szczycie skoku zmniejszone z 16 do 1 px, żeby się nie sumowało | 5c20cdd8 |
| [ ] | [wspólne] Wolvington według kodu CLAW.EXE: bije tylko z bliska (< 56 px; było 56–200), odskakuje od miecza zamiast go blokować, serie magii losowej długości (nisko / wysoko), bieg z hakiem, od razu kontra po trafieniu; dźwięki haka i niskiej magii | c35ba179 |
| [ ] | [wspólne] Drabina: na szczycie Claw nie spada już przez całą drabinę (błąd z 2ed57c71, domyślna fizyka Box2D). Gdyby jednak spadł, trzymana strzałka w górę po 16 px znów łapie drabinę (było: trzeba było ją puścić i wcisnąć jeszcze raz) | 86af145b |
| [ ] | [wspólne] Nowa fizyka (tiles4/5, build bez Box2D): ze szczytu drabiny da się zejść w bok i spaść – Claw wisiał na 0,4 px pudełka, gdy szczelina obok drabiny była tak szeroka jak on (poziom 1). Stopy na podłogach jednokierunkowych (szczyty drabin, półki, windy) węższe o 5 px z każdej strony, bliżej CLAW.EXE | 1f8c5932 |
| [ ] | [wspólne] Nowa fizyka (tiles4/5, build bez Box2D): Claw nie zawisa już w powietrzu przy krawędzi litego muru – na pasku ok. 3 px mur go zatrzymywał, ale gra nie uznawała tego za podłogę (nie dało się skoczyć). Teraz stoi i może skoczyć | fe3f4f27 |
| [ ] | [wspólne] Box2D (domyślna fizyka): ze szczytu drabiny Claw spada w bok z obu stron, jak w oryginale – przy ścianie po lewej zostawał na rogu podeszwy (poziom 1). Tylko szczyty drabin, reszta podłóg bez zmian | 43f960a4 |
| [ ] | [PS2/DC] PS2 szybciej (w logu z 21.12 poziom 2 miał 31–49 kl./s): pozycje obiektów w `float` (PS2 nie liczy `double` sprzętowo), najczęściej używany kod budowany pod szybkość, dalekie beczki prochu i kruszące się półki czekają. Klatka spóźniona o chwilę pokazuje się od razu, a nie dopiero przy następnym odświeżeniu (`dynamic_vsync=0` w port_settings.txt wyłącza) | 18c0e70a |
| [ ] | [PS2/DC] Dreamcast (i PS2): po powrocie na checkpoint albo teleporcie obiekty w nowym miejscu ruszają od razu (na Dreamcaście budziły się do 3 kroków za późno) | 18c0e70a |
| [ ] | [PS2/DC] Dreamcast: poziomy 2, 3, 6, 11, 12 i 14 też się mieszczą, wszystkie w 55–59 kl./s (2, 11 i 12 miały ok. 30, brakowało cyfr w HUD-zie). Małe grafiki dzielą strony pamięci wideo, liny są pocięte na paski bez pustego tła. Naprawiony błąd, który na prawdziwej konsoli zatrzymałby grę przy starcie (spis w ASSETS.ZIP) | 16a423ab |
| [ ] | [PS2/DC] Dreamcast: mieszczą się też poziomy 5, 7, 8, 9 i 10 (54–59 kl./s na początku poziomu). 13 się wczytuje (reszta: następny wiersz). Naprawione zawieszenie: plik poziomu był zwalniany w trakcie tworzenia obiektów (możliwe też na PS2). Program mniejszy o 0,4 MB, menu pauzy nie trzyma już 1,3 MB | 5b721d13 |
| [ ] | [PS2/DC] Dreamcast: poziom 13 ma wszystkie grafiki i 55–58 kl./s (było ok. 26; brakowało klatek Clawa i HUD-u). Każda grafika jest pocięta na pasy bez pustych brzegów, szerokie leżą w kawałkach na wspólnych stronach pamięci obrazu | a27f8544 |
| [ ] | [wspólne] Animacja obiektu wskazuje swoją klatkę zamiast trzymać jej kopię (mniej pamięci, gra bez zmian: testy fizyki 0,0 px różnicy) | 5b721d13 |
| [ ] | [PS2/DC] Dreamcast: poziom 1 mieści się w pamięci i da się w niego grać (zatrzymywał się na „out of memory”). Grafiki z paletą 8-bitową w pamięci wideo, mniejszy program (6 → 4,2 MB), wspólne klatki animacji i spis plików bez powtórzeń (te dwa także na PS2). W Flycaście ok. 58 kl./s, wczytywanie poziomu ok. 12 s (wcześniej podane 14 kl./s to błąd pomiaru: interpreter Flycasta liczy każdy rozkaz ośmiokrotnie). Dalekie obiekty i wrogowie czekają jak na PS2 i 3DS | 8396320a |
| [ ] | [PS2/DC] Dreamcast znów się uruchamia: gra stawała na starcie, a Flycast z nią („SH4 exception when blocked”). RAM-dysk nie ma folderów, więc `/ram/save/` nie powstawał i nie było config.xml; teraz pliki są wprost w `/ram/`. Bez kopii w save/ każda konsola czyta config.xml z paczki **(wspólny kod)** | 6a621eab |
| [ ] | [PS2/DC] Dreamcast: koniec losowych błędów odczytu płyty – build f99a91aa stawał na ekranie „ReClaw failed to start”, bo nie wczytał czcionki. Błąd KallistiOS, łatka `KOS-cdrom-dma.patch` | 84c86dd0 |
| [ ] | [PS2/DC] Dreamcast: grafiki tylko w pamięci wideo (były też w RAM-ie) i bez dopełniania wysokości do potęgi dwójki – w menu ok. 4 MB RAM-u mniej, „Nowa gra” się otwiera (brakowało pamięci wideo). Łatka SDL2 `SDLdc-textures.patch` | 6a621eab |
| [ ] | [PS2/DC] Dreamcast: przy braku pamięci lub błędzie komunikat na ekranie zamiast zamknięcia emulatora. | 6a621eab |
| [ ] | [skrypty] `test_dreamcast.ps1`: log gry z portu szeregowego trafia do `reclaw-serial.log` w folderze logów (był tylko w oknie konsoli) | 6a621eab |
| [ ] | [PS2/DC] Dreamcast znów się linkuje: brakowało SDL_SYS_DetachThread w wątkach KallistiOS portu SDL2 (od nowego KallistiOS ten port wątków jest używany zamiast pthreads) | 5a02e4d2 |
| [ ] | [skrypty] Testy automatyczne powtarzają się co do linijki (walki z bossami były za każdym razem inne): stałe ziarno losowania w autoplay, drżenie kamery ma własny generator. W grze bez zmian | 646520a0 |
| [ ] | [skrypty] Przejścia poziomów 2–5 (`tests/routes`) znów dochodzą do końca na nowej fizyce, z klejnotami na 2 i 4; test 30: Claw zawisa przy krawędzi litego muru (naprawione w fe3f4f27). Nagrane przy skoku 134 px; dostrojone do 145 px w 89093102. W grze bez zmian | 0f3bdd75 |
| [ ] | [skrypty] Przejście całego poziomu 6 na nowej fizyce (`tests/routes/l06_shipyards.txt`): od startu do pokonania Wolvingtona i klejnotu, bez śmierci (z leczeniem i nietykalnością jak w pozostałych). Nagrane przy skoku 134 px; dostrojone do 145 px w 89093102. W grze bez zmian | 3996e1af |
| [ ] | [skrypty] `scripts/routes.py`: sprawdza przejścia poziomów i sam je naprawia po zmianie fizyki (też walki z bossami); przejścia 2–6 działają ze skokiem 145 px. W grze bez zmian (tylko polecenia testera na Linuksie) | 89093102 |
| [ ] | [wspólne] Poziom 7: ruchoma winda na linie (x 26010–26550) nosi Clawa na płycie. Wcześniej stawał w powietrzu nad bloczkiem, 160 px wyżej, więc nie dało się na nią wskoczyć z półki i droga dalej była zamknięta. Obie fizyki | ae8c38fa |
| [ ] | [skrypty] `scripts/routes.py find`: sam szuka przejścia nowego poziomu; przejścia 7 i 8 (Gabriel, klejnot), trasa 6 dostrojona do nowej walki Wolvingtona. W grze bez zmian | b251d52b, 06cf7476 |
| [ ] | [wspólne] Claw nie zawisa już w powietrzu, gdy przy trzymanej strzałce w górę skoczy w chwili, w której zaczyna patrzeć w górę (ok. 1 s; wisiał na szczycie skoku, póki nie puściło się strzałki). Czas patrzenia liczy się od lądowania. Obie fizyki; test 32 | da102a5e |
| [ ] | [skrypty] Drugie przejście całego poziomu 9 (`l09_pirates_cove.txt`, ze ścieżką `.path`, więc `routes.py fix` umie je naprawiać); `find` zna prawdziwe trasy wind; przejście 8 dostrojone. W grze bez zmian | 495469ef, cc4f9baf |
| [ ] | [skrypty] Przejścia poziomów 2, 4, 6, 7 i 8 dostrojone do nowych wrogów, pułapek i bossów; `routes.py` gra bez dźwięków (`RECLAW_NO_SOUNDS=1`), bo długość kwestii bossów zmieniała walki, a nie każde CLAW.REZ ma dźwięki – trasy działały tylko u tego, kto je nagrał. W grze bez zmian | 8e70a9ef |
| [ ] | [wspólne] Fizyka: ciała i kontakty w kolejności utworzenia, a nie adresów w pamięci – ta sama gra przy tych samych klawiszach; nie powinno być widać różnicy | 8e70a9ef |
| [ ] | [skrypty] Przejścia całych poziomów 9, 10 i 11 na nowej fizyce, ze skokiem 145 px (`tests/routes/l09_start_to_map.txt`, `l10_start_to_marrow.txt`, `l11_start_to_map.txt`): od startu do kawałka mapy, a na 10 do pokonania Marrow i klejnotu; bez śmierci i teleportów, z leczeniem i nietykalnością jak w pozostałych. W grze bez zmian | 8d5cb2ca, 8d5a7e7c |
| [ ] | [skrypty] Przejście całego poziomu 12 na nowej fizyce (`tests/routes/l12_start_to_aquatis.txt`): od startu do pokonania Aquatisa dynamitem i klejnotu, bez śmierci i teleportów. W grze bez zmian | 16ce05ec |
| [ ] | [skrypty] Przejścia całych poziomów 13 i 14 na nowej fizyce (`tests/routes/l13_start_to_redtail.txt`, `l14_start_to_omar.txt`): od startu do pokonania Red Taila i Omara i do klejnotów, bez śmierci i teleportów, z leczeniem i nietykalnością. U Omara miecze ognia i lodu są z konsoli (jak w `tests/bossfight/l14.txt`), nie z bocznych sal. W grze bez zmian | 5f196e6b, 41ce6b93 |
| [ ] | [skrypty] `scripts/routes.py fix`: faza znikających kołków (`--phase`), wznawianie (`--go-on`), walki z Marrow i Aquatisem prowadzone wieloma drogami naraz; `scripts/route_search.py`: szybkie skoki po kołkach, dynamit, miecze. W grze bez zmian | ac47c7c7, 41ce6b93 |
| [ ] | [skrypty] Drugie przejście poziomu 12 (`tests/routes/l12_undersea.txt`, z klejnotem). `routes.py find` zna skalne trampoliny, kolce i skoki z wnęk, a nowego życia przy fladze nie bierze już za przejście do bossa. Przejście 8 dostrojone po zmianie początku poziomu i warpów. W grze bez zmian | 5066772c, 11a4028c, 1c334ed8 |
| [ ] | [skrypty] Przejścia całych poziomów 1 (`l01_la_roca`), 13 (`l13_tiger_island`, z Czerwonym Ogonem i klejnotem) i 14 (`l14_tigers`, z Omarem i klejnotem, do końca gry). `routes.py` umie walczyć z Omarem (na zmianę lodowy i ognisty miecz, potem ciosy na półce), zna gejzery i robi dwa skoki pod rząd (krążące windy, znikające kołki). W grze bez zmian | ba01edb6 |
| [ ] | [skrypty] Testy powtarzają się na każdej maszynie: otwarcie poziomu liczone krokami gry, a nie zegarem, rysowana każda klatka, `routes.py` zaczyna zawsze od nowej gry (`RECLAW_NO_SAVES=1`, nie rusza zapisów); przejścia 8 i 12 dostrojone. Zwykła gra bez zmian | d1e7b376 |
| [ ] | [skrypty] `scripts/route_search.py` – sam znajduje klawisze przejścia poziomu (Linux, wiele kopii działającej gry); testy (`RECLAW_AUTOPLAY`) powtarzają się także na zajętym komputerze: kolejka zdarzeń bez limitu 20 ms, kamera bez drżenia. Zwykła gra bez zmian | 50d05394 |
| [ ] | [skrypty] Przejścia poziomów 2–6 ze zbieraniem skarbów (`tests/treasure`, skok 145 px, nowa fizyka): od startu do bossa (2, 4, 6) albo kawałka mapy (3, 5), bez śmierci. Skarby: 354/517, 311/467, 394/483, 264/352, 141/334. Walk z bossami nie ma. Sprawdzanie: `scripts/routes/check_routes.py`; nagrywanie: `find_route.py`. Trasy 3–6 nagrane od nowa po zmianach wrogów i pułapek (687f1c7b, c2aebd99); wszystkie sprawdzone na cf9ed409. W grze bez zmian | a6372ca0, 699c63dc |
| [ ] | [skrypty] Tester: `treasure` (zebrane / pominięte skarby), `steprand` (losowość zależna tylko od numeru kroku), `RECLAW_FAST=2` (bez rysowania). W grze bez zmian | a6372ca0 |
| [ ] | [PS2/DC] Poprawka kompilacji PS2: listy kodów liter w GameFont (po literach rosyjskich PS2 się nie budowało) | d8362ba2 |
| [ ] | [wspólne] Litery menu: cyfry z obrazków listy poziomów (Nowa gra) – nazwy własnych poziomów w Wczytaj poziom w całości literami gry (było: z cyframi całe innym fontem) | 08b935f5 |
| [ ] | Claw podnosi i rzuca zwykłych wrogów; podnoszenie atak + góra, rzut atakiem | 28ddbe3, 33803c1 |
| [ ] | Zegar gry równo z czasem rzeczywistym (był 4% wolniejszy) | 54522f9 |
| [ ] | Tempo chodzenia i wspinania jak na nagraniach oryginału; animacja chodu przyspiesza z rozbiegiem i kocimiętką | 019d9c5, 483bfef |
| [ ] | Balansowanie na krawędzi (tylko na krawędziach kafli, nie na windach ani kołkach); limit 60 FPS; Esc w trybie lustra; skoki bossów | e7c889a, bd05e60, e246cfd |
| [ ] | Animowane dekoracje 100 ms na klatkę; domyślna głębokość (Z) dekoracji | f1c4983, 93f926e |
| [ ] | Plany tła wybierane po nazwie z pliku poziomu; plany działają mimo brakujących kafli | ce0b6b0, 9080dab |
| [ ] | Klejnot bossa leci łukiem w stałe miejsce | 1688704 |
| [ ] | Kameleony znikają i pojawiają się jak w oryginale | f51524f |
| [ ] | Tygrysy z poziomu 14 walczą jak w oryginale | ecd384e |
| [ ] | Bossowie z mieczem przyjmują tyle trafień co w oryginale | 785f56d |
| [ ] | Raux: blokuje 1 na 10 ciosów, przeskakuje stojącego Clawa, cofa się i podchodzi | 723fbd5, 26dedb0, b4b1c7e |
| [ ] | Katherine i Wolvington blokują; Katherine odskakuje przy zamachu | e106a67, c1fb99d |
| [ ] | Wolvington: decyzje w walce jak w CLAW.EXE | 4cbbbc3 |
| [ ] | Gabriel: walka jak w CLAW.EXE; dźwignia armaty | 14c1d66, 93f926e |
| [ ] | Marrow: papuga i zapadnie; nóż i pistolet | e916393, 841d177 |
| [ ] | Aquatis: walka jak w CLAW.EXE | b23ed51 |
| [ ] | Red Tail: walka jak w CLAW.EXE; szczątki niesione wiatrem | 68761ea, 657296b |
| [ ] | Omar: walka jak w CLAW.EXE (pierścień przy lawie, druga faza na górze); Omar w treningu bossów | 456f254, 5788fe3, b6439d1 |
| [ ] | Poziom 11: lasery | 6b387c1 |
| [ ] | Poziom 12: spadające stalaktyty, trzęsienie ekranu (strefy i trzęsienie u Aquatisa), znaki „Sign” nie są tworzone | c748d07, 8959255, ab45c33 |
| [ ] | Własne poziomy: flaga końca poziomu (GAME_CHECKEDFLAG), kafle 902/910/912; dźwięki, których poziom nie ma (poziomy 3, 12, 13), grają pliki pożyczone z innych poziomów – **inaczej niż oryginał, który tam milczy** (szczegóły w DO_PRZETESTOWANIA) | 6f7d6b1, 4c5b0c6 |
| [ ] | Szczury z armatami chodzą i strzelają jak w oryginale; wrogowie bez ściany w pobliżu znów patrolują (błąd granicy patrolu) | 3d56e2d |
| [ ] | Trzęsienie ekranu we wszystkich miejscach z oryginału (beczka, dynamit, napis bossa); świst wiatru Red Taila tylko póki wieje | 26f7945 |
| [ ] | Napis „Defeat …”: uderzenie i głos naraz w chwili lądowania napisu, bez drugiego napisu po nim | ed118db |
| [ ] | Katherine: bicz albo kopniak z bliska (50 px), po 5 pkt, dźwięki bicza i docinki jak w CLAW.EXE | 62c49fe |
| [ ] | Obrażenia bossów jak w CLAW.EXE: Le Rauxe 5 (i mniejszy zasięg cięcia), Omar 30, macki Aquatisa 5, bomby Gabriela 5 | 0df5141 |
| [ ] | Poziom 13: tło w drugiej połowie poziomu | 5788fe3 |
| [ ] | Bieganie jak przed zmianą „ruch jak w oryginale”: 337 px/s (z kocimiętką 412), bez rozpędu, w powietrzu tak samo | 0538994 |
| [ ] | Cofnięte 0538994: znowu prędkości z CLAW.EXE (225 px/s, po rozpędzie 285, w powietrzu zawsze 225) – nie wskakuje na stopnie nieosiągalne w oryginale | 820ee73 |
| [ ] | Obiekty mają głębokość (Z) z poziomu jak w CLAW.EXE: na poz. 14 liny i kruszące się kołki przed lawospadami (nie za nimi); skarby za Kapitanem | ee71985 |
| [ ] | Śmierć w lawie: Kapitan nie „wstaje” niewidzialny z zerowym zdrowiem – ginie i odradza się (albo koniec gry) | b2b0728 |
| [ ] | Kod „skok bez ograniczeń” znowu działa (z ruchem jak w oryginale kapitan wznosi się, dopóki trzymasz skok) | f5734bc |
| [ ] | Kruszące się kołki/krzaki mają prostokąt kolizji z CLAW.EXE: na liście u Katarzyny (poz. 4) wskakuje się z miejsca | a89045d |
| [ ] | Katherine: walka zaczyna się po intro (gdy jej imię zniknie z ekranu), a nie od razu po wejściu Clawa; miecz blokuje 4 razy na 10 (było 6), każdy cios osobno – blok nie blokuje już wszystkich następnych ciosów; nie blokuje, gdy sama atakuje lub robi salto | 1c49559c |
| [ ] | Wszyscy bossowie zaczynają później: żaden nie walczy już w trakcie intro (LaRaux i Wolvington też czekają), a po intro (zniknięciu napisu) każdy czeka jeszcze 1,5 s, zanim zaatakuje – Claw rusza od razu | bb4c8e44 |

## Filmy [wspólne]

| Status | Zmiana | Commity |
|---|---|---|
| [ ] | [wspólne] Menu w trakcie filmu: Start / A / Enter / dotknięcie zatrzymuje film i rozwija małe menu: Pomiń, Język audio (osobne podmenu z językami, jak w menu głównym; film leci dalej od tego samego miejsca w nowym języku), Napisy wł./wył. i – gdy włączone – Język napisów (takie samo podmenu, zmiana od razu widoczna). B = wstecz, Start / dotknięcie obok = wróć do filmu. B / Escape bez menu pomija od razu, jak dotąd | 1a184238 |
| [ ] | Zremasterowane filmy na każdej platformie: `movies/movie_XX.mp4` (H.264+AAC), `.avi` (Xvid+MP3, jak w Crazy Hooku), `.mpg` (MPEG-1); FFmpeg w buildach CI (atomowe operacje dla FFmpeg na PS2); na PS2 znów filmy i strona „Odtwórz film” – zbyt ciężkie formaty zablokujemy po testach | 258cca7, 3209276, f7dfde7 |
| [ ] | PS4: naprawione budowanie (Minimap.cpp, biblioteki Vorbis) | 3209276, f7dfde7 |
| [ ] | Filmy: przyciski sprawdzane w każdej klatce (na PS2 filmu nie dało się pominąć); PS2/DC: obraz filmu w 16-bitowym formacie renderera zamiast konwersji SDL, spóźnione klatki pomijane, linia w logu o tempie filmu; w logu lista padów; bez smugi na lewej krawędzi filmu | cb484da, e932e27 |
| [ ] | Filmy w folderach języków jak w Crazy Hooku: `movies/PL/`, `movies/EN/`… (wielkie litery też), pliki `CLAW0.avi`–`CLAW8.avi` = filmy 1–9 (logo z CLAW.FEC), brakujący plik = oryginał; `movies/RU-ALT/` jako „Russian Alternative” w przełączniku Język filmów | 99bcc20e |

## Menu i interfejs [wspólne]

| Status | Zmiana | Commity |
|---|---|---|
| [ ] | [wspólne] HUD: złota ramka paska bossa trzyma się czerwonego paska przy każdym zoomie, na 3DS jest na górnym ekranie razem z paskiem; cyfry amunicji, żyć i zdrowia nie nachodzą na siebie, bez kropki po dwójce | 1a030d44 |
| [ ] | Drugi ekran (3DS, GamePad Wii U): po zmianie języka gry fonty otwierane od nowa – cyrylica dla rosyjskiego od razu, bez restartu | 5d25be41 |
| [ ] | Opcje → Język: Język gry zmienia się od razu (bez restartu) – menu wczytuje się z danych wybranego języka i wraca na stronę Język; gdy danych nie da się otworzyć, nic się nie zmienia, a wybór działa po restarcie | 6a13c613 |
| [ ] | Opcje → Język: trzy przełączniki – Język gry (foldery data/<kod>/, po ponownym uruchomieniu), Język napisów (jak gra / każdy język z napisami w lang/<kod>/subtitles/ lub movies/*_<kod>.srt) i Język filmów (jak gra / data/<kod>/ z CLAW.FEC lub movies/<kod>/ z odnowionymi filmami); napisy i filmy zmieniają się od razu; pozycja Język zawsze dostępna | 2c3fc8f9 |
| [ ] | Wydania hiszpańskie, portugalskie, rosyjskie: nowe pozycje menu literami z ich obrazków menu, z małymi literami (GameFont w trybie mieszanej wielkości liter); napis z literą, której w menu nie ma, idzie zwykłym fontem; ekrany Sterowanie / Twórcy jak dla innych wydań | 284f9898 |
| [ ] | Teksty portu po rosyjsku (`lang/ru/`); ES/PT teksty menu zwykłą pisownią zamiast WIELKICH LITER; dla rosyjskiego ekrany portu (wyścig, bossowie, Kody, font ReClaw) fontem Droid Sans z cyrylicą zamiast Cinzel | 284f9898 |
| [ ] | Nazwy poziomów (wybór poziomu, tytuły filmów „Po …”) w DE/ES/PT/RU jak na oficjalnych ekranach wczytywania (LEVEL<n>/SCREENS/LOADING.PCX z wydań 1.4.4.4), np. RU „Темница”, „Дуэль”, „Замок”, ES „Almenaje”, DE „Die Palisaden” | 0cedd50e |
| [ ] | Wydanie niemieckie: nowe pozycje menu portu literami z niemieckich obrazków menu (jak przy PL/EN), z Ä Ö Ü; wydanie rozpoznawane też bez folderu data/de/ (obrazek SCHWIERIGKEIT 400 px) | 377d9329 |
| [ ] | Wydanie japońskie (angielskie menu SINGLE PLAY, OPTION…): litery z obrazków wspólnych z wersją angielską (bez W); folder data/jp/ lub data/ja/ | 5f489dde |
| [ ] | Nowe języki tekstów portu: niemiecki, francuski, hiszpański, włoski, portugalski (`lang/<kod>/menu/strings.txt`, 254 teksty, wbudowane w paczki). Działa z `data/de/` itd. albo z `<Language>de</Language>` w config.xml | f0dfc660 |
| [ ] | Inne języki niż PL/EN: nowe pozycje menu portu (Zarządzaj zapisami, Grafika, Kody…) nie są już puste – tekst z tłumaczenia; font ReClaw i nazwy poziomów w trybach bossów też tłumaczone | f0dfc660 |
| [ ] | Nierozpoznane wydanie gry (ani polskie, ani angielskie obrazki menu): teksty portu po angielsku zamiast po polsku | f0dfc660 |
| [ ] | Tryb bossów, przegrana: po angielsku „You lost!” (było „Defeat”, ten sam klucz co „Pokonaj” przed walką); po polsku bez zmian | f0dfc660 |
| [ ] | Koniec gry → menu: poziom ściemnia się do czerni (~0,5 s), a menu rozwija się wałkiem od środka jak przy starcie (bez wyścigu, trybów bossów, PS2 / DC) | c002c1fb |
| [ ] | Tryby bossów: między poziomami czarny ekran zamiast mignięcia menu głównego (bez jego muzyki) | 73b14f7 |
| [ ] | Opcje > Grafika: przednia warstwa wł./wył.; wygładzanie na PC | 8ca3c9e |
| [ ] | Filmy, mapa tytułowa i ekran startowy bez podwójnego powiększenia | 20ff627 |
| [ ] | Wybór własnych poziomów: komunikat o pustym folderze w języku gracza, prawdziwa ścieżka | 67206af |
| [ ] | Komenda konsoli `konamicode` | 6241caa |
| [ ] | Błąd przy budowaniu pozycji menu: złapany i zapisany w logu z nazwą pozycji | 340446e, 9975e29 |
| [ ] | Konsola: `konamicode` (i każda komenda) działa za pierwszym razem – znak ` / ~ z otwarcia konsoli nie trafia już do wpisywanego tekstu | 17010e8 |
| [ ] | Konsola: ciemne, półprzezroczyste tło zamiast czerwonego wzoru | 3807df3 |
| [ ] | Listy (Skrzyżuj szpady ponownie itd.): tło na całą szerokość, wszystkie pozycje jedną czcionką (litery X i Q w czcionce menu) | a670aa7 |
| [ ] | Wczytaj poziom (własne poziomy): tło na całą szerokość; ekran nie powiększa się razem ze skalą gry | 5c7e96a |
| [ ] | Wygładzanie: obrazki PCX z menu (np. „POWRÓT”) bez różowej obwódki, wygładzone tak jak reszta | 9ebf1cb |
| [ ] | Czcionka menu w trzech rodzajach: Klasyczna (bez cienia), Cieniowana (cień pod każdą pozycją), ReClaw | 552cd1c |
| [ ] | Kursor-miecz także na liście bossów („Skrzyżuj szpady ponownie”) i w „Wczytaj poziom” | 552cd1c |
| [ ] | Wygładzanie działa też na pozycje menu pisane literami z gry (nie tylko na „POWRÓT”) | 759a34b |
| [ ] | Font Cieniowany: cień także pod oryginalnymi obrazkami menu (STEROWANIE, DŹWIĘK, POWRÓT…); „CZCIONKA” → „FONT: KLASYCZNY / CIENIOWANY / RECLAW” | 095f85d |
| [ ] | Font Klasyczny: także mniejsze pozycje (POZIOM TRUDNOŚCI, kody, tryby eksperymentalne, lista własnych poziomów) bez cienia | 4e6ac39 |
| [ ] | Menu: zaznaczone oryginalne obrazki (STEROWANIE, DŹWIĘK, POWRÓT…) bez czerwonej obwódki – ta sama jasna poświata co przy pozycjach z liter gry (GRAFIKA…) | 54c53cc |
| [ ] | Wczytaj poziom: nazwy poziomów, komunikat o pustym folderze i ścieżka literami z gry (przy foncie ReClaw – fontem ReClaw) | 8323e98, 759a34b |
| [ ] | Tryby bossów: stoper staje, gdy boss pada, a walka kończy się dopiero po złapaniu klejnotu („zbierz klejnot!”) | 7d687c7 |
| [ ] | Napis „Pokonaj <boss>” literami z gry, gdy CLAW.REZ nie ma obrazka BOSSNAME dla poziomu | 7d687c7 |
| [ ] | Switch (i inne buildy ze śledzeniem startu): gra nie wywala się zaraz po starcie („begin InitializeFont”) | d74512a |
| [ ] | PS2 / Dreamcast bez FFmpeg (filmy tylko .mpg): na PS2 brakowało pamięci i po wczytywaniu był czarny ekran | 5fbc710 |
| [ ] | Wczytywanie poziomu jak w oryginale: menu gaśnie (0,5 s), ekran wczytywania rozjaśnia się z czerni (0,75 s) i gaśnie po wczytaniu (0,27 s); pasek jak w oryginale (180×10, ciemnoczerwony na czarnym); wałek odsłaniający poziom pokazuje dalszy kawałek poziomu w lustrze, ze światłem pośrodku (bez zdublowanych pasów) | 2e0a869 |
| [ ] | Wałek otwierający poziom: obraz na wałku w pełnej wielkości przy pełnym ekranie (był pomniejszony, bo zrzut poziomu miał rozmiar okna); w reclaw.log linia „Level opening: …” z rozmiarami | 3764620 |
| [ ] | Wałek rusza dopiero, gdy Claw stoi (poziom działa chwilę za czarnym ekranem, ~10 klatek) – na wałku nie ma już Clawa w pozie wspinania / spadania | b65a167d |
| [ ] | Opcje → Język → Język interfejsu: teksty portu (menu, komunikaty, napisy „jak gra”) w innym języku niż dane gry, przy jednym CLAW.REZ; napisy w menu literami z gry, gdy wydanie ma wszystkie litery, inaczej zwykłym fontem; grafika, głosy, ekrany wczytywania i filmy „jak gra” zostają z REZ. Przy okazji: klucz `" (en = English…)"` w strings.txt znów czytany (miał „ = ” w środku) i przetłumaczone teksty rozdzielczości / „jedna wersja gry” | fa25c425 |
| [ ] | Pełny font menu z liter gry: brakujące znaki (cyfry, Ą…Ż, Ä Ö Ü ß, francuskie, hiszpańskie, portugalskie, czeskie, węgierskie, cyrylica, małe litery) brane z innych wydań w `data/` o tym samym kroju (PL / EN+JP+ES+PT / DE+RU) i tej samej wielkości, znaki diakrytyczne nakładane na oryginalną literę, a reszta rysowana fontem `menufont.ttf` (EB Garamond, OFL) w kolorach, cieniowaniu i grubości kresek liter wydania; na PC arkusz wszystkich liter w `save/menu_font_<kod>.png`; `reclaw --menu-font <Assets/CLAW.REZ> <kod> <plik.png> [kod=Assets…]` robi to bez gry | 49257415, 978e7bc6 |
| [ ] | Wydanie japońskie: obrazki „終了しますか？” (wyjście), „はい(Y)” i „いいえ(N)” zostają też przy czcionce ReClaw (nie zamieniane na angielski tekst); przy innym języku interfejsu niż dane – tekst w tym języku | 2a3a02a5 |
| [ ] | Rosyjski: oficjalne wydanie Russobit-M = `ru` (Russian), dotychczasowe rosyjskie z paczki Crazy Hook = `ru-alt` (Russian Alternative); rozpoznawanie po obrazkach menu i po folderach `data/ru/`, `data/ru-alt/`; litery menu z wydania Russobit (32 wycięte, Ш Ъ Ю złożone), `lang/ru` z oficjalnymi nazwami poziomów i filmów Russobit (Стена, Тропа, Волк, Храм… / Побег, Таверна, Церемония…), `lang/ru-alt` z poprzednimi; REZ dłuższy niż jego katalog (przepakowany, „Leonardo's Claw game packer”) wreszcie się otwiera; grubość rysowanych liter liczona ze średniej szerokości kresek | 6783064a |
| [ ] | Czarny ekran po zmianie języka interfejsu (np. polski REZ, interfejs English): „Wczytaj grę” miała tekst tylko po polsku i bez angielskiego menu Gry jednoosobowej się nie budowało; teraz bierze tekst z obrazka gry, a gdy pozycji nie ma czym narysować – jej oryginalne obrazki zamiast braku menu | 325309c2 |
| [ ] | Opcje → Grafika: pozycje nie zachodzą już na siebie (9 rzędów co 34 px od 162, tytuł wyżej; wcześniej ściskane do 25 px); Opcje → Język: rzędy co 42 px przez auto-układ; auto-układ nigdy nie daje rzędów bliżej niż 32 px | c0490015 |
| [ ] | Język interfejsu bez „Rosyjski alternatywny” (wygląda tak samo jak rosyjski); zapisane `ru-alt` działa jak `ru`; „Jak gra” przy wydaniu Alternative dalej bierze jego nazwy | 99b5cd20 |
| [ ] | „Russian Alternative” → „Russian Bootleg” (PL: Rosyjski bootleg), kod `ru-alt` → `ru-bootleg`: foldery `data/ru-bootleg/`, `movies/RU-BOOTLEG/`, `lang/ru-bootleg/`; stare `data/ru-alt/`, `movies/RU-ALT/` i zapisane `ru-alt` w ustawieniach dalej działają | 060f4fc6 |
| [ ] | Windows: proces to ReClaw.exe z ikoną ReClaw i opisem „ReClaw” w Menedżerze zadań (build CI robił openclaw.exe bez ikony i bez opisu, przemianowany tylko w paczce) | 48a6d934 |
| [ ] | Opcje → Język: na razie ukryte „Język gry” i „Język napisów” (pozycje w MENU.xml zakomentowane, kod został – wrócą później); zostają Język interfejsu i Język filmów | 277ce3c3 |
| [ ] | Na razie ukryte: Odtwórz film → pierwsza pozycja (film 1, w polskim wydaniu obrazek „Wybór scen”; reszta listy przesunięta o rząd w górę) i Opcje → Poziom trudności (zostaje ten zapisany w `port_settings.txt`, `difficulty=`); pozycje w MENU.xml zakomentowane | 8e09d7bf |
| [ ] | Odtwórz film w foncie ReClaw: nazwy filmów jak na obrazkach wydań, bez numerów (PL: Wstęp, Ucieczka, Z lasu, Tawerna, Pościg, Znowu razem, Wyspa tygrysów, Spotykamy się znowu, Ceremonia; EN/JP, DE, ES, PT, RU Alternative z ich obrazków; RU – Russobit; FR/IT przetłumaczone z angielskich) | 6b6679aa |
| [ ] | Menu główne: na razie ukryty Tryb wieloosobowy (pozycja w MENU.xml zakomentowana) | 73e15acb |
| [ ] | Wersja 0.2 (prawy dolny róg, log, plik .exe); w lewym dolnym rogu menu głównego „by Herbaciarz” (w oryginale jest tam nazwa gracza) | 7ac5ad60 |
| [ ] | Kody (Konami → Kody w menu pauzy): ukryte „Tryby eksperymentalne” (słabo przetestowane; ustawienie `experimental=` w port_settings.txt działa dalej); oryginalne kody MP… (MPKFA, MPJORDAN, MPSCULLY… – cała lista) wpisane w konsoli: „Nice try!”, co 10. raz „Ten kod to już relikt. Stare bramy otwierają się teraz poprzez rytuał z lat 80.”; konsola pisze polskie litery | bfeab69d, 3760b33e, 50d42ba4 |
| [ ] | Opcje → Grafika: na razie ukryta Rozdzielczość (menu główne i menu pauzy; jeszcze słabo przetestowana) | 98d0d69f |
| [ ] | Ukryta Rozdzielczość nie działa też w tle: zapisane wcześniej `resolution=` (np. 800x600) jest pomijane – gra startuje w rozmiarze z config.xml i tak wypełnia pełny ekran; `resolution_test=1` w port_settings.txt włącza ją do prób | 9ad4928a |
| [ ] | Ekrany-listy (Rozdzielczość, listy języków, Kody…) we wszystkich 3 fontach: ReClaw – czcionką ReClaw jak menu, Cieniowany – z cieniem, Klasyczny – bez cienia (wcześniej zawsze litery gry, a pozycje listy zawsze z cieniem) | 1c1e432c |
| [ ] | **Tylko claw-experimental:** Rozdzielczość znowu widoczna (menu główne i pauzy) i zapisana działa przy starcie; na claw-main i claw-main-test ten commit jest cofnięty (tam dalej ukryta) | 2293327c |
| [ ] | PC: widok normalny (Przybliżenie 100%) pokazuje 480 wierszy planszy jak oryginał na 640x480 – w oknie 1281x720 skala 1,5 (było 1: 720 wierszy, plansza bardzo oddalona); HUD odpowiednio większy; `<Scale>` w config.xml liczy się od tego; RECLAW_WINDOW bez zmian | ab4b2dd3 |
| [ ] | [wspólne] Prawy analog działa jak mysz: rusza kursorem-szablą w menu i na ekranach-listach, wciśnięcie (R3) = lewy przycisk myszy; wszystkie platformy z prawym analogiem i przeglądarka. New 3DS: C-stick (nie da się go wcisnąć), PS Vita: brak R3 – wskazaną pozycję zatwierdza zwykły przycisk (A / ✕) | a1b7763b |
| [ ] | [wspólne] Ekran wczytywania w wybranym foncie: Cieniowany i ReClaw – „Poziom N”, nazwa poziomu i „Wczytywanie…” pisane przez grę (w języku interfejsu) na pergaminie bez napisów; Klasyczny – obrazek z gry bez zmian. Obrazki bez napisów: `scripts/make_loading_plates.py` | 20496c79 |
| [-] | [wspólne] Opcje → Grafika → Shadery (menu główne i pauza): lista „Bez efektów / Efekt CRT” zamiast przełącznika TAK/NIE; z `filters_test=1` także filtry pikseli | 20496c79; cofnięte w 28ac29b5 |
| [ ] | [wspólne] Opcje → Język: Język interfejsu i Język filmów otwierają listę języków (było przeskakiwanie po kolei) | 20496c79 |
| [ ] | [wspólne] Jednolity font wszędzie: Sterowanie i Twórcy (były zawsze literami gry z cieniem; teraz zmieniają się z fontem, w Klasycznym bez cienia), dopiski pod listami, krótkie komunikaty, „Pokonaj <boss>”, czas i liczniki, Wczytaj poziom (tytuł i Powrót), „Koniec życia” w pauzie poza polskim | 20496c79 |
| [ ] | [wspólne] Opcje → Grafika → Font i (w pauzie) Widok otwierają listy zamiast przeskakiwać po kolei; lista fontów zostaje otwarta i od razu pokazuje się w wybranym. Ukryty na razie Poziom trudności też ma listę (dalej ukryty) | 7d070eb1 |
| [ ] | [wspólne] claw-main-test: opcje znowu przełączają się w miejscu, bez podmenu: Widok (pauza), Font, Efekt CRT TAK/NIE (zamiast „Shadery”). Język interfejsu i Język filmów zostają listami; Rozdzielczość, Poziom trudności i filtry pikseli dalej ukryte | 6bfdc9ec |
| [ ] | [wspólne] Opcje → Poziom trudności znowu widoczny, jako lista (Super łatwy, Łatwy, Normalny, Trudny). Obrażenia Clawa ×0,5 / ×0,5 / ×1 / ×1,5; leczenie ×1,5 / ×1,5 / ×1 / ×1; życia na start 9 / 9 / 6 / 3; zdrowie bossów 50 / 75 / 100 / 125 %; Super łatwy bez strzelających pułapek; osobne zapisy | d3aba74a |
| [-] | [wspólne] Opcje → Grafika → Font i (w pauzie) Widok otwierają listy zamiast przeskakiwać po kolei; lista fontów zostaje otwarta i od razu pokazuje się w wybranym. Ukryty na razie Poziom trudności też ma listę (dalej ukryty) | 7d070eb1; cofnięte w 28ac29b5 |
| [ ] | [wspólne] Opcje znowu przełączają się w miejscu, bez podmenu: Widok (pauza), Font, Efekt CRT TAK/NIE (zamiast „Shadery”), Poziom trudności. Język interfejsu i Język filmów zostają listami | 28ac29b5 |
| [ ] | [wspólne] Opcje → Grafika → Filtr (menu główne i pauza), przełączany w miejscu: Brak → Scale2x → 2xSaI → xBR; działa razem z Efektem CRT. Obrazki 2× większe, ok. 4× więcej pamięci. PC, Switch, Vita, Wii U, PS4, Android, handheldy z Linuksem; na 3DS, PS3, PS2, Dreamcaście, PSP i Wii tylko z `filters_test=1`. Tylko claw-experimental: na claw-main ma zostać ukryty | f5aac1f3 |
| [ ] | [PC] Rozdzielczość też przełącza się w miejscu („Rozdzielczość: 1280x720”; Domyślna, potem kolejne z listy dla wybranych Proporcji), zamiast listy. Po zmianie wielkości okna zaznaczenie zostaje na tej pozycji, a kursor myszy idzie za nią | 28ac29b5 |
| [ ] | [wspólne] Opcje → Poziom trudności znowu widoczny (Super łatwy, Łatwy, Normalny, Trudny). Obrażenia Clawa ×0,5 / ×0,5 / ×1 / ×1,5; leczenie ×1,5 / ×1,5 / ×1 / ×1; życia na start 9 / 9 / 6 / 3; zdrowie bossów 50 / 75 / 100 / 125 %; Super łatwy bez strzelających pułapek; osobne zapisy | d3aba74a |
| [ ] | [wspólne] Poziomy trudności: etapy i punkty kontrolne odblokowane na trudniejszym są też otwarte na łatwiejszych (Trudny → Normalny → Łatwy → Super łatwy), nigdy odwrotnie; własne zapisy łatwiejszego zostają bez zmian, przejęte mają co najmniej tyle żyć, ile nowa gra; także po „Resetuj postęp”. Lista filmów odświeża się po zmianie poziomu trudności | 57cdaf48 |
| [ ] | [wspólne] Naprawione: flaga zapisu na innym poziomie trudności niż Normalny nadpisywała też zapisy Normalnego (`SAVES.XML`) | 57cdaf48 |

## Windows / macOS [PC]

| Status | Zmiana | Commity |
|---|---|---|
| [ ] | macOS: druga wersja dla starszych systemów – `reclaw-macos-legacy-arm64.zip` (Apple Silicon, macOS 11+) i `reclaw-macos-legacy-x86_64.zip` (Intel, macOS 10.15+); SDL2 zbudowane ze źródeł w środku programu | 22165ff4 |
| [ ] | [skrypty] Wydania na GitHubie zawierają też macOS: cztery paczki (Apple Silicon i Intel, zwykła 14+ i legacy); jeśli build ich nie ma, wydanie powstaje bez nich, z ostrzeżeniem | 994940a5 |
| [ ] | macOS Apple Silicon: gra uruchamia się na Macu bez Homebrew (biblioteka SDL3 była w aplikacji pod starą nazwą – okno z błędem zamiast gry) | d15d680a |
| [ ] | macOS: gra zapisuje `save/reclaw.log` (jak na Windows); po każdym buildzie GitHub uruchamia ReClaw.app na Macu Apple Silicon i Intel – zrzut ekranu i log w paczkach `macos-start-test-*` | 20170086 |
| [ ] | Menu główne: WYJŚCIE na końcu listy (jak w oryginale), z pytaniem „Czy chcesz wyjść?” Tak / Nie – tylko na PC (Windows, Linux, macOS) | 17d16cfd |
| [ ] | Lustrzane klawisze do nagrań obok oryginału; okno 4:3 z Enterem | acb881d, 0fb977b |
| [ ] | Spokojny komunikat o braku CLAW.REZ | 0fb977b |
| [ ] | Klawisze czytane po scancode; log w save\reclaw.log | 9591c2f |
| [ ] | Ostry obraz na ekranach ze skalowaniem (np. 150%) | 323d916 |
| [ ] | Obszar gry: klawisze + i − (więcej / mniej poziomu) i „Widok” w Opcje > Grafika | 20e7f92 |
| [ ] | Wygładzanie działa też w menu (tła i przyciski PCX/PNG) | e868154 |
| [ ] | Opcje > Grafika > Pełny ekran wł./wył. działa (zapamiętany); bez awarii przy wyjściu z gry po wygładzaniu menu | 7d212ad, bddc120 |
| [x] | libwap: IO.h → WapIO.h (kompilacja na Windows) – **w claw-main-test** (9976b6c) | 2741c1b |

## Android [Android]

| Status | Zmiana | Commity |
|---|---|---|
| [ ] | [wspólne] Bez folderów `data/pl` i `data/en`: `CLAW.REZ` albo foldery `Assets` i `Sounds` trafiają prosto do `data/`, język rozpoznawany jest po obrazkach menu (stary zapis z usuniętego folderu już nie przeszkadza). Własne foldery języków dalej działają. `Sounds` obok `Assets` jest używany. README: gdzie co wrzucić i jakie języki (**w claw-main**: 9bee4f9f) | 763bc541 |
| [ ] | [wspólne] Niewłaściwy `CLAW.REZ` (pusty – 168 bajtów, ucięty albo obcy) jest rozpoznawany na starcie: gra bierze rozpakowane pliki z folderu `Assets` obok (albo wprost z `data/<język>/`), a gdy ich nie ma, pokazuje, który plik jest zły, jego rozmiar i co skopiować. Wcześniej gra zamykała się bez słowa. Na Androidzie kopiowane są też foldery `Assets` i `Sounds` (z licznikiem plików) (**w claw-main**: e103f445) | 15e3ea5c |
| [ ] | Ekran wyboru folderu Games/Reclaw i kopia zapisów, przeniesione z `claw-main` | 5aff5b4a |
| [ ] | [wspólne] Dotyk i mysz: ekran wyników i GAME OVER przechodzi się stuknięciem (klikiem) w dowolnym miejscu; na ekranach-listach (Język, Shadery, Kody, bossowie, własne poziomy) wybierany jest wiersz pod palcem, a nie podświetlony, strzałki ^ / v przewijają, stuknięcie obok listy cofa (**w claw-main**: e393bc8e) | d30adac |
| [ ] | Kursor-miecz widoczny także przy dotyku: stoi tam, gdzie ostatnio dotknięto ekranu (**w claw-main**: d1c2d419) | bda694c |
| [ ] | [Switch] [3DS] [Wii U] Dotyk jak na Androidzie. Switch: kursor na listach idzie za palcem. 3DS: ekran wyników reaguje na dotyk, listy i menu filmu widać też na dolnym ekranie. Wii U: menu i ekran wyników także na GamePadzie, dotyk trafia tam, gdzie palec. Vita: bez osobnych zmian (działa przez zmianę wspólną) (**w claw-main**: d1c2d419) | bda694c |
| [ ] | [Android] [PC] Lupy − / + na ekranie i klawisze + / − podczas gry zmieniają też skalę rysowania: znikają czarne pasy z prawej i u dołu po oddaleniu lub przybliżeniu. SDL podaje własną kopię obrazu gry zamiast niego samego, więc nowa skala nie była ustawiana, a kamera miała już nowy rozmiar (na PC dotyczy pełnego ekranu) | 8d48916d |
| [ ] | Przybliżenie / oddalenie planszy jak na PC: Opcje → Grafika → Widok (menu pauzy), lupy − / + na ekranie, klawisze + / − klawiatury; dodatkowo widoki bliższe niż oryginał: 120 % i 140 %. Obraz gry rysowany w 720 liniach (było 480), wygładzanie do wyboru w Grafice (domyślnie włączone, jak na Switchu) | a0e3b492 |
| [ ] | Ikony sterowania dotykowego: miecz = zbliżenie Clawa w pełnym pchnięciu szablą (klatka 27 z CLAW.REZ, wygładzona i z obrysem; wcześniej klatka, na której szabli prawie nie było widać); zmiana broni = broń w ręku (pistolet, magia, dynamit – wycięte z HUD) między dwiema strzałkami | a0e3b492, 94867e95, 014e7272 |
| [ ] | Opcje → Grafika: suwak „Widoczność dotyku” (0–100 % co 10, obok przycisk-próbka); przy 0 % przyciski niewidoczne, ale działają | a0e3b492 |
| [ ] | [PC] + / − na pełnym ekranie zmienia widok od razu (skala nie trafiała do obrazu pełnego ekranu) | a0e3b492 |

## Widok, wygładzanie i sterowanie na konsolach

| Status | Zmiana | Commity |
|---|---|---|
| [ ] | [wspólne] Widok (oddalanie planszy: 100, 90, 80, 70 %, Opcje → Grafika w menu pauzy) działa też na Switchu, Vicie, Wii U, PS4, PSP, Steam Decku, PortMasterze i PS Classic; na Switchu i Vicie kod był, ale według kodu się nie włączał (gra rysowała do obrazu 854×480) – do sprawdzenia w reclaw.log: linie „Rendering at” i „View zoom”. Obraz rysowany w 720 liniach (Vita 544, Steam Deck 800) zamiast 480, żeby po oddaleniu nie ginęły szczegóły; widok normalny pokazuje tyle samo planszy co dotąd. Wii U i PS4: opcja wygładzania. Steam Deck, PortMaster, PS Classic: wygładzanie domyślnie włączone, bez opcji Pełny ekran i Rozdzielczość. PSP: oddalony widok pokazuje do 388 linii (było 272) i wygładza się sam | 11f4ebaa |
| [ ] | [PS2/DC] [Wii] Bez opcji Proporcje – obraz jest już 4:3 (na PS2 dodawała czarne pasy) | f3af7c09 |
| [ ] | [PS2/DC] [Wii] PS2: w menu ✕ / ○ zamiast A / B i plansza „Sterowanie” z przyciskami PlayStation; własne plansze dla Dreamcasta i Wii (Wiilot poziomo). Dreamcast: spust L zmienia broń, spust R pokazuje mapę (nie było do tego przycisków); Wii: − zmienia broń | fd99682d |

## PS2 i Dreamcast [PS2/DC]

Zmiany za `#if` dla PS2/Dreamcast – na pozostałych platformach kod działa jak wcześniej.
Wyjątki oznaczone **(wspólny kod)**: zmieniają kod używany na wszystkich platformach,
więc warto je sprawdzić także na PC/Switchu.

| Status | Zmiana | Commity |
|---|---|---|
| [ ] | [PS2/DC] Opcje → Grafika → Obraz TV: PAL 50 Hz, NTSC 60 Hz, na PS2 też 480p i „Automatycznie” (region konsoli; dotąd zawsze NTSC), zmiana od razu, z powrotem po 10 s bez potwierdzenia; „Płynność”: pełna albo połowa klatek (25/30), szybkość gry bez zmian | 14bc3425 |
| [ ] | Bez soundfontu, prototypy aktorów czytane przy pierwszym użyciu, ścieżki host: | 4ce5732, 47228ee, 40043aa |
| [ ] | std::min/max na int (Omar, Gabriel) – kompilacja PS2 **(wspólny kod, bez zmiany działania)** | 219d79e, 3668144 |
| [ ] | Pliki menu wczytywane przy użyciu, nieobsłużone wyjątki w logu | 6859a9a |
| [ ] | Bez animacji przewijania tytułu i menu | c10fead |
| [ ] | Filmy wyłączone; za duże obrazki zmniejszane do tekstur GPU | 0d0888a, 0c8c2f2 |
| [ ] | Stos 1 MB | 71179c6 |
| [ ] | `shared_ptr` bez semafora jądra na obiekt (menu stawało na 48. obrazku) | e74df86 |
| [ ] | Strony menu budowane przy wejściu, usuwane przy wyjściu **(wspólny kod przełączania stron)** | 6ab052e |
| [ ] | Kolory jak w grze (łatka SDL dla PS2); pliki poziomu czytane przy użyciu | b9e0e84 |
| [ ] | Kafelki poziomu jako jeden tekst w XML | 31b5d5b |
| [ ] | Obiekty poziomu tworzone po 16; muzyka menu zwalniana; mniejszy bufor CLAW.REZ **(wspólny kod ładowania poziomu)** | 63131f6 |
| [ ] | Więcej pamięci na poziom: program kompilowany na rozmiar (-Os, bez nieużywanego kodu), stos 256 KB, bez drugiego obrazu ekranu ładowania | c6798a7 |
| [ ] | Ślady w logu do diagnozy (menu, obrazki, pamięć) | 5e8d100, 160b617, 8013935, 62c08f7 |
| [ ] | PS2: napisy z liter gry (np. ZARZĄDZAJ ZAPISAMI) i obrazki PNG w menu nie są przepalone – łatka SDL połowi alfę tekstur 32-bitowych | 13376c6 |
| [ ] | PS2/DC: w logu pamięć i czas tworzenia aktorów poziomu według typu (co 250 aktorów) – do szukania, co zjada pamięć | 964ab10 |
| [ ] | PS2/DC: aktorzy nie trzymają kopii swojego XML (tylko dla zapisów stanu / wyścigu) – mniej pamięci w poziomie; listy plików animacji zapamiętane – szybsze wczytywanie | 69469b2 |
| [ ] | PS2/DC: plik poziomu (WWD) zwalniany po utworzeniu obiektów; listy kafelków bez zapasu; w logu pamięć planów i ich kolizji | 2fdb8d8 |
| [ ] | PS2: grafiki gry (PID) jako tekstury 8-bitowe z paletą (GS T8 + CLUT) – połowa pamięci tekstur, kolory dokładnie jak w oryginale (łatka SDL) | cd6f345 |
| [ ] | PS2: własny dekoder WAV (połowa pamięci dźwięków), obrazki PCX 8-bitowe z paletą; PS2/DC: ostra plansza wczytywania 4:3 z CLAW.REZ zamiast rozmazanej poszerzonej | 043d507 |
| [ ] | PS2/DC: pamięć podręczna nie dubluje dźwięków (bufor tylko liczony), bajty plików PID i dużych PCX zwalniane po zrobieniu obrazka; poprawka ostrej planszy wczytywania | d543092 |
| [ ] | PS2: pasek wczytywania wraca (łatka SDL nie wybiera formatu z paletą dla zwykłych tekstur), XMI nie wczytywane przy wyłączonej muzyce, pamięć podręczna 2 MB (licznik = prawdziwa zawartość), dalekie obiekty i wrogowie wstrzymani, lżejsza fizyka (jak 3DS/PS3) | b08b544 |
| [ ] | PS2/DC: strażnik w logu – gdy przez 3 s nie ma klatki, zapisuje gdzie stoi gra (faza, ostatni aktor, ostatni plik) | b7c0314 |
| [ ] | PS2: nieudany assert, nieobsłużony wyjątek i exit() zapisywane w reclaw.log (z fazą gry, aktorem, plikiem) | a3c530c |
| [ ] | [PS2/DC] Muzyka XMI nigdy nie wczytywana (brak banku dźwięków – tylko zajmowała pamięć) | e26f5d1 |
| [ ] | [PS2] Tekstury 8-bitowe uzupełnione pikselami krawędzi (kolorowe kropki/kreski przy krawędziach grafik); przełącznik `<PalettedTextures>` w config.xml (false = wszystko 16-bit, test crasha emulatora) | 9cf0983 |
| [ ] | [PS2] Nieudane malloc/calloc/realloc/memalign w kodzie C (SDL, gsKit, Box2D) zapisywane w reclaw.log – szukanie cichego crasha w poziomie 1 | c92f1f8 |
| [ ] | [PS2] Efekt śmierci/teleportu bez zapamiętanego obrazu poziomu (560 KB, przy każdej śmierci brakowało pamięci; renderer PS2 i tak nie rysuje do tekstur) | 6bef78d |
| [ ] | [PS2] Błędy procesora (zły adres, błąd szyny, dzielenie przez zero…) zapisywane w reclaw.log z adresem w programie zamiast cichego zawieszenia | 017bba2 |
| [ ] | [PS2] Watchdog, błędy procesora i „ReClaw alive” co 20 s także na port szeregowy EE (log PCSX2) – działa nawet gdy IOP/zapis reclaw.log stoi | b9f220f |
| [ ] | [PS2] Wątek watchdoga ponad głównym wątkiem gry (priorytet 0 zamiast 32 – wcześniej nie działał, gdy gra kręciła się w pętli) | 8d13da3 |
| [ ] | [wspólne] `<AudioDriver>` w config.xml (sekcja Audio): wybór sterownika dźwięku SDL, np. `dummy` = cisza bez sprzętu dźwiękowego (test crasha PCSX2) | dbba414 |
| [ ] | [PS2] Plik `save/log_serial.txt` = log tylko na port szeregowy EE (emulog.txt PCSX2), gra nic nie zapisuje przez host: | d6c4f88 |
| [ ] | [PS2/DC] Przed ekranem mapy (koniec poziomu) opróżniane pamięci podręczne grafik, dźwięków i plików – na PS2 brak pamięci = czarny ekran po kawałku mapy | 6243aee |
| [ ] | [PS2/DC] Ekran mapy czyta kopię swojego XML (opróżnienie pamięci podręcznych zwalniało go w trakcie – znowu czarny ekran) | 3ad9c35 |
| [ ] | [wspólne] Pamięć podręczna zasobów: plik, który nie mieści się w pamięci, jest pomijany zamiast wywalać grę (PS2: muzyka mapy 650 KB po poziomie 1) | 1d81a40 |
| [ ] | [PS2/DC] Przed zbudowaniem strony menu opróżniana pamięć podręczna plików (Kody w menu pauzy w poziomie 1: brak pamięci, czarny ekran) | 698c686 |
| [ ] | [wspólne] Muzyka, która nie mieści się w pamięci, jest pomijana zamiast wywalać grę (PS2: mapa po poziomie 1, druga próba) | bb085b7 |
| [ ] | [PS2] Renderer: pamięć tekstury zwalniana dopiero po wysłaniu klatki do GS (wcześniej śmieci w VRAM: kropki przy skarbach, znikające cyfry HUD) | 14f18cc |
| [ ] | [PS2/DC] Zdarzenie, którego obsłudze brakuje pamięci, jest pomijane zamiast restartu gry (dźwięk tła mapy po poziomie 1) | 598dfe1 |
| [ ] | [PS2] `new (std::nothrow)` zwraca NULL bez rzucania wyjątku (rzucony wyjątek nie docierał do catch – każdy brak pamięci kończył grę, także mapę po poziomie 1) | 2633307 |
| [ ] | [PS2/DC] Drzewo kolizji Box2D od razu na 16384 węzły (576 KB) przy tworzeniu świata – rośnięcie w trakcie ładowania poziomu 2 kończyło się crashem | 99b88f9 |
| [ ] | [PS2/DC] Bieżąca paleta trzymana jako kopia (wskaźnik do pamięci podręcznej po jej opróżnieniu dawał śmieciowe kolory: zielone prostokąty wokół grafik, zepsute cyfry HUD) | 31637e0 |
| [ ] | [PS2] Zapis stanu / cofanie czasu (tryby eksperymentalne) zablokowane – z experimental=1 poziom 1 zajmował 24 MB i brakowało pamięci (czarny ekran) | 6440a62 |
| [ ] | [PS2/DC] Tablica drzewa kolizji Box2D (576 KB) rezerwowana raz przy starcie programu i używana przez każdy poziom – po mapie nie było już ciągłego bloku na nią | 4c94b65 |
| [ ] | [wspólne] Pliki z CLAW.REZ czytane od razu do docelowego bufora (wcześniej każdy plik chwilowo dwa razy w pamięci – PS2: muzyka mapy 2×650 KB, restart) | c77b243 |
| [ ] | [wspólne] Box2D: kafelki poziomu nie trafiają do bufora ruchu (PS2, poziom 2: 256 KB na ~20000 kafelków nie weszło – zero kolizji, Claw spadał przez podłogę) | daaa1a1 |

## PSP, Wii i PlayStation Classic (nowe porty, eksperymentalne) [PSP] [Wii] [PSC]

| Status | Zmiana | Commity |
|---|---|---|
| [ ] | [PSP] Port na PSP (EBOOT.PBP): poziom 1:1 na 480×272, rysowanie przez GPU, fizyka kafelkowa bez Box2D; PSP-2000 i nowsze (64 MB) albo Vita z Adrenaline | 23ebf690, 61c66431 |
| [ ] | [PSP] Łatka SDL: obrazki zajmują tyle pamięci, ile mają pikseli, a nie do następnej potęgi dwójki (130×130: 36 zamiast 128 KB) | 23ebf690 |
| [ ] | [PSC] Port na PlayStation Classic (Project Eris / AutoBleem); brakujące funkcje SDL (konsola ma 2.0.5) w `psc_sdl_compat.c` | 0b8fb287 |
| [ ] | [Wii] Port na Wii (boot.dol, Homebrew Channel): GX, obrazki 16-bitowe z przezroczystością; Wiilot poziomo, Nunchuk, Classic Controller, pad GameCube. Buduje się tylko w GitHub Actions | f89bbf14 |
| [ ] | [PS2/DC] Wspólny przełącznik `RECLAW_LOWMEM` zamiast powtarzanej listy konsol; PS2 bez zmian, na Dreamcaście zapisy stanu wyłączone jak na PS2 | 61c66431 |
| [ ] | [skrypty] CI: paczki reclaw-psp, reclaw-wii, reclaw-psclassic | d406b85a |

## Skrypty testowe [skrypty]

| Status | Zmiana | Commity |
|---|---|---|
| [ ] | [skrypty] psp-test.bat: PPSSPP na Direct3D 11 (inna grafika: `-Grafika vulkan` / `opengl`), folder z logami otwiera się po awarii PPSSPP albo po 12 s ciszy w logu, w logach `awaria.txt` (Dziennik zdarzeń Windows) i `przebieg.txt` | fa91c759 |
| [ ] | [skrypty] psp-test.bat: logi (reclaw.log, ppsspp.log) trafiają do `logs\claw-psp\` już w czasie gry, a folder otwiera się także, gdy gra się wysypie lub zawiesi | 5ad27f0c |
| [ ] | [skrypty] psp-test.bat: najnowszy build PSP z claw-experimental w PPSSPP (dane gry z buildów testowych, logi w `logs\claw-psp\`) | 55299b62 |
| [ ] | [skrypty] Po przeniesieniu folderu z testami ReClaw znów się uruchamia: martwe dowiązania `data\pl\Assets` i `Custom` są tworzone od nowa, atrapa CLAW.REZ z CrazyHooka (poniżej 1 MB) jest usuwana też z `data` i z folderu obok ReClaw.exe; gdy danych gry nie ma, skrypt mówi to wprost | 4fb87b10 |
| [ ] | Comparision-newphysics.bat: build experimental z nową fizyką (kafelki) obok CrazyHooka, z nagrywaniem przycisków (`builds\reclaw-windows\experimental\save\rec_*.txt`); także klawisze z lustra | 31a3d47d |
| [ ] | Nagrywanie przycisków w poziomach (`<RecordInput>1</RecordInput>`: `save/rec_*.txt`, na PS2 linie `[rec]` w logu → `scripts/rec_from_log.py`) i tester fizyki u mnie (`scripts/physics_test.py`, `tests/physics/`) – porównuje Box2D z kafelkami i odtwarza nagrania MK | 6075dae7, 1f7ea1bd, 65716c4a |
| [ ] | Skrypty Windows: gdy nowszy build jeszcze się buduje – pytanie (20 s, domyślnie czekaj) i czekanie na niego zamiast uruchamiania starej paczki; „ostatnia gotowa” zamiast „najnowsza” | 12ae04f, e14c61c |
| [ ] | Plansze-skróty do bossów (boss-levels.bat): ten sam start przed bossem w oryginale (Load Custom Level) i w ReClaw (Własne poziomy) | 48fe85b |
| [ ] | Test Switcha w Ryujinxie (pobranie, uruchomienie bez praw administratora, logi) | 1912a03, 4829e8b, 7f3c235, 6ad1194, c830da8 |
| [ ] | Porównanie z oryginałem jednym kliknięciem | 40a1a3e, b8385d0, 2b2d66e, 71dea9f, 538658f |
| [ ] | Gałąź claw-ps2 i test w PCSX2 | 70005d5, 61b1972, 9f445bf, 5515b9d |
| [ ] | Skrypty: oryginał z builds\crazyhook-windows, ps-test → ps2-test | c6798a7 |
| [ ] | [skrypty] Build 3DS na GitHubie nie pada, gdy serwer devkitPro odpowiada błędem 403: biblioteki z obrazu kontenera, a gdy ich brak – trzy próby pobrania (jak Wii U). W grze bez zmian | e38f8126 |
| [ ] | Skrypty: paczka Windows szukana w buildach danej gałęzi (wcześniej starsze gałęzie ginęły za 50 najnowszymi paczkami); komunikat, gdy Windows się nie zbudował | f235370 |
| [ ] | Nowy zestaw skryptów testowych (main / main-test / experimental, Switch / PS2 / Dreamcast) i gałęzie claw-main-test, claw-switch, claw-dreamcast | 3f5ab16, 328a568 |
| [ ] | Porządek w folderze testów: na wierzchu tylko pliki .bat, a .ps1 i .py w podfolderze `skrypty\` (`builds\` i `logs\` bez zmian) | af9bda84 |
| [ ] | `reclaw-windows.ps1`: paczki Windows od 242344a4 nie rozpakowywały się („W paczce nie ma ReClaw.exe”) – działa nowy i stary układ paczki | af9bda84 |
| [ ] | `test_dreamcast.ps1`: włącza log we Flycaście także wtedy, gdy ustawienia nie ma jeszcze w emu.cfg; log brany z `data\flycast.log` | af9bda84 |
| [ ] | `test_ps2.ps1`: nie kopiuje już starego reclaw.log z wcześniejszej sesji (log gry jest w emulog.txt) | af9bda84 |
