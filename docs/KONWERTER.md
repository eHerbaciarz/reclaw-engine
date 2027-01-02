# ReClaw Asset Converter

Program przygotowuje kopię własnego CLAW.REZ i opcjonalnych plansz WWD dla konsoli. Użyj silnika ReClaw z obsługą RCS1 (zmiana `e010bad1`). Starsze wydania mogą wyświetlać pomniejszone grafiki w złym rozmiarze.

## Windows

1. Rozpakuj cały katalog. Pozostaw archiwa silników ZIP w podkatalogu `packages` obok `ReClaw-Converter.exe`.
2. Uruchom program i wybierz konsolę. Dla PSP-1000 użyj `reclaw-psp-mpg.zip`. Ten wariant odtwarza MPG i nie obsługuje MP4 ani AVI.
3. Wskaż oryginalny plik CLAW.REZ. Sprawdź dobraną paczkę silnika. Puste pole ZIP oznacza utworzenie samych danych. Używaj zaufanych paczek. Program rozpoznaje układ plików, ale nie sprawdza wersji kodu w podanym ZIP.
4. Opcjonalnie wybierz jeden WWD albo wklej ścieżkę folderu z wieloma WWD. Zasoby planszy powinny być w sąsiednim podfolderze o tej samej nazwie bez rozszerzenia.
5. W tej wersji silnika pozycja wczytywania WWD wymaga ustawienia `experimental=1`. Zaznacz **Włącz menu eksperymentalne** tylko dla paczki testowej. Ta opcja może odsłonić również inne funkcje testowe. Program tworzy nowy `save/port_settings.txt` i nie nadpisuje istniejących ustawień. W grze wybierz tryb dla jednego gracza, a potem **Wczytaj poziom**.
6. Wybierz miejsce zapisu i kliknij **Utwórz paczkę**. Program zakłada nowy katalog. Nie zapisuje zmian w oryginale. Domyślne miejsce to `Wyniki` obok programu.
7. Sprawdź raport `conversion.json`. Na PSP skopiuj katalog `PSP` z wyniku do głównego katalogu karty pamięci. Przed wymianą wcześniejszej instalacji zachowaj jej kopię wraz z `save`. Nie mieszaj wydania MPG z plikami FFmpeg. Filmy i własne zapisy przenieś osobno.

## Profile

Wartości określają procent szerokości i wysokości wybranych obrazów PID. Interfejs, drobne grafiki i obrazy z własną paletą pozostają w oryginale. Wymiary logiczne, położenie klatek i dane planszy pozostają bez zmian. Mniejsze grafiki tracą szczegóły. Obniżenie częstotliwości WAV ogranicza pasmo dźwięku.

| Profil | Otoczenie | Animacje | Dźwięki WAV | Katalog gry |
| --- | ---: | ---: | --- | --- |
| psp1000 | 33% | 33% | 11 025 Hz mono | PSP/GAME/RECLAW |
| psp1000large | 25% | 25% | 11 025 Hz mono | PSP/GAME/RECLAW |
| psp1000detail | 33–50% | gracz 42%, reszta 33–50% | 11 025 Hz mono | PSP/GAME/RECLAW |
| psp | 75% | 100% | bez zmian | PSP/GAME/RECLAW |
| ps2 | 50% | 75% | 11 025 Hz mono | reclaw |
| dreamcast | 50% | 75% | 11 025 Hz mono | reclaw-dreamcast/disc |
| old3ds | 50% | 75% | bez zmian | 3ds/reclaw |
| new3ds | 75% | 100% | bez zmian | 3ds/reclaw |
| wii | 75% | 100% | bez zmian | apps/reclaw |
| original | 100% | 100% | bez zmian | reclaw |

Wariant `psp1000detail` zachowuje 42% wymiarów klatek gracza. Na poziomach 8, 9 i 13 otoczenie i przeciwnicy mają 33%. Na 6, 7 i 14 otoczenie ma 33%, a animacje przeciwników 50%. Na pozostałych poziomach oba ustawienia wynoszą 50%. Inne wspólne zasoby oraz luźne pliki plansz własnych używają ustawienia 33%. Na PSP-1000 zacznij od podstawowego profilu, jeśli zależy Ci na większym zapasie pamięci.

Program zachowuje indeksy palety, zapisuje obraz PID w RLE, a oryginalne wymiary w polach RCS1. Wybrane WAV PCM są zapisywane jako 8-bitowe mono. Pliki z dodatkowymi znacznikami pętli i nieobsługiwane formaty pozostają bez zmian. Program kopiuje WWD, ANI, Lua i XMI. Dostępność mechanik i skryptów zależy od portu. W przypadku Dreamcast wynik wymaga jeszcze zbudowania obrazu płyty zgodnie z instrukcją portu.

## Uruchamianie ze źródeł

Python 3.10 lub nowszy. Do okna potrzebny jest Tkinter. Bez argumentów program otwiera okno. Przykład użycia z terminala w katalogu repozytorium

```text
python tools/reclaw_convert.py --profile psp1000 --rez "CLAW.REZ" --package "packages/reclaw-psp-mpg.zip" --custom "custom" --output "Wyniki/PSP-1000"
python -m unittest discover -s tests -p test_reclaw_convert.py
python -m PyInstaller --onefile --windowed --name ReClaw-Converter tools/reclaw_convert.py
```

Dwa ostatnie polecenia uruchamiają testy i budują EXE. Tylko budowanie wymaga PyInstaller. Opcje `--package` i `--custom` można pominąć. Z `--custom` można dodatkowo użyć `--experimental-menu`. Profil `original` służy do kopiowania danych bez ZIP. Archiwum po konwersji nie jest przyjmowane jako źródło kolejnej konwersji.

## Wyniki kontroli

### PSP i skrypty plansz własnych • silnik 36988d72

Obie wersje PSP mają włączoną obsługę skryptów Lua z folderu `LOGICS`. Korzystaj z zaufanych plansz. Obsługa API CrazyHook jest częściowa. Wczytanie skryptów nie oznacza, że wszystkie ich funkcje zadziałają. W tym zestawie silnik `36988d72` jest w obu paczkach PSP i w paczce 3DS. Pozostałe paczki zachowują wcześniejsze wersje.

Na PSP-1000 do CAFTA Part 13 użyj profilu **duże plansze (25%)** (`psp1000large`) i paczki MPG. Do kampanii pozostał domyślny profil 33%. Zostaw zaznaczoną opcję menu eksperymentalnego do testowania własnych plansz. W działającej już instalacji zachowaj kopię zapisów i ustawień. Przy zmianie profilu ponownie przetwórz oryginalny CLAW.REZ i zasoby własnej planszy. Podmiana samego EBOOT.PBP nie zmienia rozmiaru grafiki.

W starszej wersji `f908c27b` przy włączonym Lua dłuższa próba CAFTA na 32 MB z grafiką 33% zakończyła się błędem pamięci po wejściu w śmiertelny obszar. W profilu 25% test z tą samą sekwencją sterowania trwał 110 sekund od startu świata bez tego błędu. Sterta przy starcie spadła z 14 658 do 13 798 KiB. Największy z 23 odczytów po starcie wyniósł 14 472 KiB. Cena za ten zapas to mniej szczegółowa grafika. Na profilu 64 MB z FFmpeg sprawdzono zwykły start planszy.

W CAFTA Part 13 na profilu 32 MB silnik wczytuje 11 skryptów Lua i 9 obiektów skryptowych z WWD. Warstwa `Cave Background` jest tłem. Silnik rozpoznaje nazwy klatek flagi z dodatkowymi zerami. Pirat przy X = 864 stoi na szczycie drabiny. Przy starcie liczba nieudanych prób ustawienia przeciwników na podłożu spadła z 36 do zera.

W pierwszej zasadzce skrypt tworzy 5 marynarzy i 9 piratów. Silnik szuka podłoża do ośmiu kafelków w dół dla postaci tworzonych podczas gry na własnych planszach. Wykrywa też pokład łodzi. Flagi własnej planszy zmieniają punkt odrodzenia w pamięci, bez zapisu do kampanii.

Aby ruszyć łodzią, stań przy lewej krawędzi pokładu, obróć się w lewo i uderz mieczem w linę. Następnie przejdź na środek pokładu. Przeciwnicy mogą zepchnąć gracza za burtę. Przy brzegu wskocz na kamień w wodzie. Poczekaj na wybicie, a gdy postać zacznie lecieć w górę, skieruj ją w prawo do flagi.

W wersji `b514c212` PSP odczytuje pliki własnej mapy bezpośrednio do bufora zasobu. Dla większych plików PCM mono 8 bitów 22 050 Hz przy wyjściu mono 16 bitów 11 025 Hz dekoder korzysta z tego samego bufora. Jeden długi dźwięk tła z folderu mapy może pozostać w rezerwie 208 KiB do końca działania skryptów planszy.

Przy zwykłym starcie CAFTA Part 13 w PPSSPP zajętość sterty wyniosła 14 013 KiB na profilu 32 MB i 28 237 KiB na profilu 64 MB z FFmpeg. Na 32 MB to o 183 KiB więcej niż w `ac7ad59c` przy starcie. Podczas przeprawy największa z próbek zajętości sterty wyniosła 14 993 KiB.

Na profilu 32 MB wszystkie cztery próby przeprawy przez trzy zasadzki zakończyły się aktywacją flagi na brzegu przy 70–80 punktach zdrowia. W każdej próbie odczytano tło jaskini raz w 27 ms. W trzech próbach z dodatkowym głosem syreny (`00460010.wav` jako `LEVEL/QAVOICE.WAV`) odczyty trwały 23–24 ms, w tym 24 ms przy pierwszym odczycie tuż przed brzegiem. W logach nie było błędów pamięci ani ostrzeżeń o braku nowej klatki.

W wersji `ac7ad59c` przy brzegu zdarzał się ponad 10-sekundowy przestój przy odczycie dźwięku jaskini i błąd pamięci przy dekodowaniu głosu syreny. W pośredniej wersji `cc219bec` wczytanie testowego głosu zajęło w jednej próbie 15 067 ms. Próby sprawdzają wczytywanie danych i postęp rozgrywki. Wyjście audio było wyciszone, a część przeprawy przyspieszono. Nie oceniano jakości dźwięku ani płynności gry na konsoli.

### Kampania • poprawki poziomów 3, 5 i 8

W wersji `36988d72` złodziej przy drabinie na poziomie 3 sprawdza oparcie pod stopami, gdy środek postaci wypada nad otworem. Na poziomie 5 silnik tworzy łamliwe deski przed strażnikami i uwzględnia je przy ustalaniu granic patrolu. Po rozpadzie desek nie zostaje pod nimi stałe podłoże. Na poziomie 8 czujnik przycisku armaty Gabriela zachowuje pozycję z WWD.

W wyciszonym PPSSPP na profilu PSP-1000 (33%, MPG) wystartowało 14/14 poziomów. Na PSP z 64 MB (75%, FFmpeg) sprawdzono poziomy 3, 5 i 8. W Azaharze na profilu Old 3DS uruchomiono te same trzy poziomy z pliku 3DSX. Paczka zawiera też CIA, którego instalacji nie sprawdzano. Na wszystkich trzech profilach test pozycji potwierdził ustawienie złodzieja, 17 strażników oraz czujnika. Poprzednie logi z PSP-1000 zawierały 19 błędów ustawiania na podłożu. W nowych logach nie ma tych błędów. To testy startu, bez przejścia całej kampanii i walki z Gabrielem. W osobnej próbie na PSP-1000 z profilem 25% ponownie sprawdzono przeprawę po trzech zasadzkach i aktywację flagi w CAFTA Part 13.

Na Windows w wersji noBox sprawdzono też zachowanie postaci z bliska i podniesienie armaty po trafieniu w przycisk. Te próby używają teleportacji. W zwykłej paczce noBox trasa `l8_win.txt` kończy się bez zaliczenia poziomu zarówno przed zmianą, jak i po niej. Pierwsza śmierć na kolcach wypada w kroku 935. Powtórka wymaga osobnego wariantu testowego opisanego w `tests/windows/campaign/README.md`.

Do weryfikacji użyj trzech oddzielnych logów z tej samej wersji i profilu, po co najmniej trzech pomiarach pamięci od startu gry. Kolejność argumentów odpowiada poziomom 3, 5 i 8.

```sh
python tests/check_campaign_floor.py level03.log level05.log level08.log
```

### Sprawdzanie CAFTA Part 13

Po co najmniej trzech pomiarach pamięci od startu świata uruchom w katalogu źródeł `python tests/check_cafta13.py ścieżka/do/reclaw.log`. Dla osobnych prób na kopiach WWD z przesuniętym punktem startowym użyj opcji `--scenario`. Współrzędne startu są w `tests/check_cafta13.py`. Dostępne próby obejmują klątwę (`curse`), pierwszą zasadzkę (`ambush`), drabinę (`pirate`), flagę (`checkpoint`) i start obok łodzi (`boat`).

Do pełnego testu łodzi na osobnej kopii mapy ustaw start na 19260,8090 i dopisz zawartość `tests/cafta13_boat_trace.lua` na końcu kopii `LOGICS/Boat.lua`. Włącz grę, odczekaj kilka sekund na pokładzie, przetnij linę i dopłyń do końca. Uruchom kontrolę z opcją `--scenario crossing`. Po udanym skoku na brzeg użyj `--scenario landing`, aby sprawdzić także pozycję gracza przy fladze i jej aktywację. Komunikaty `Lua: no sound: QA` w tej próbie przenoszą współrzędne do logu. Nie dodawaj tego kodu do kopii używanej do zwykłej gry.

Na PSP-1000 dodaj do `--scenario landing` opcję `--audio ambient`. Test wymaga jednego odczytu i zachowania dźwięku jaskini. Zgłasza przerwę wykrytą przez watchdog oraz wczytanie WAV trwające co najmniej sekundę po rozpoczęciu rozgrywki.

Do próby `--scenario landing --audio voice` na kopii mapy użyj pliku `/level11/sounds/siren/00460010.wav` z własnego archiwum po konwersji w profilu 25%. Umieść jego kopię w folderze mapy jako `LEVEL/QAVOICE.WAV`. W dopisanym kodzie za `tick = tick + 1` dodaj `if tick == 6320 then PlaySound("LEVEL_QAVOICE") end`. Test kontroluje też dekodowanie próbki w buforze wejściowym. Wariant z powtórzeniami wywołuje ten sam dźwięk w krokach 375, 2450, 5180 i 6320.

### Wcześniejsze testy konwertera


Silnik `e010bad1`, konwerter `d6ecd4f7`. W sprawdzonym CLAW.REZ zachowano 13 228 wpisów. Profil podstawowy PSP-1000 zmniejszył 9004 grafiki i 510 WAV. Rozmiar pliku spadł ze 118,2 do 82,4 MiB. Wariant z większą liczbą szczegółów zajmuje 84,7 MiB. Program sprawdza wpisy po przebudowie i zapisuje sumy SHA-256 w raporcie.

| Emulator i wariant | Start kampanii | Najwyższy odczyt sterty przy starcie |
| --- | ---: | ---: |
| PPSSPP, PSP-1000, MPG | 14/14 | 14 460 KiB na poziomie 13 |
| PPSSPP, PSP-1000, MPG, więcej szczegółów | 14/14 | 14 652 KiB na poziomie 13 |
| PCSX2, PS2 FFmpeg | 14/14 | 19 650 KiB na poziomie 13 |
| Azahar, Old 3DS, 3DSX | 14/14 | 26 584 KiB na poziomie 9 |

Każdy poziom uruchamiano oddzielnie z pominięciem menu. Po rozpoczęciu rozgrywki zebrano co najmniej trzy próbki pamięci na PSP, dwie na PS2 i jedną na 3DS. Odczyty obejmują stertę raportowaną przez silnik. Na poziomach 3, 5 i 8 powtórzyły się znane z oryginalnych danych błędy wykrywania podłoża. W osobnym teście wariant PSP-1000 z FFmpeg wyczerpał pamięć na poziomach 9 i 13.

Dodatkowo w PPSSPP wczytano poziomy 9 i 13 z menu zapisu w profilu z większą liczbą szczegółów. Pomoc w pauzie otworzyła się i gra działała po powrocie. W podstawowym profilu sprawdzono w ten sposób poziom 13. Testy opierają się na logach. Nie sprawdzono wizualnie jakości obrazu, przejścia całych plansz ani działania na fizycznych konsolach.

### Własne plansze przed zmianami w silniku

Przetworzono 640 plansz i potwierdzono zachowanie WWD oraz 968 skryptów Lua. Raport podaje rozmiar największego bloku danych WWD według nagłówka w polu `custom.largest_wwd_block_bytes`. Silnik podczas rozpakowywania potrzebuje miejsca także na warstwy, obiekty i tekstury.

- Na PSP-1000 w profilu z większą liczbą szczegółów z menu wystartowała Dark Prison.
- PSP-1000 odrzuciła CAFTA Part 13 jako nieprawidłowy plik podczas próby z profilem podstawowym i pierwotną paczką MPG. Ten sam WWD został przyjęty na PSP z 64 MB. Sam blok po rozpakowaniu ma 4 650 600 bajtów. Przyczyny błędu walidacji nie ustalono jednoznacznie.
- Na emulowanej PSP z 64 MB CAFTA Part 13 wystartowała w dwóch wersjach. Ostatnie odczyty sterty wyniosły 24 657 KiB przy 33% i MPG oraz 39 497 KiB w profilu PSP z FFmpeg. Obie wersje zgłosiły 9 niewczytanych obiektów CustomLogic, 36 błędów wykrywania podłoża i nierozpoznaną warstwę Cave Background. Nie potwierdzono możliwości ukończenia planszy.

### Wcześniejszy test CAFTA Part 13 • wersja acd313ed

Wersja `acd313ed` odczytuje skompresowane WWD na urządzeniach z małą pamięcią i na 3DS w porcjach po 16 KiB. Silnik zwalnia dane wykorzystane przy budowaniu świata i zapisuje powtarzające się kafelki w krótszej postaci. Konwerter pozostawia oryginalny plik WWD bez zmian. Do uzyskania tego efektu trzeba zaktualizować silnik w paczce.

W wersjach `RECLAW_LOWMEM` bez Lua silnik na własnych planszach tworzy wybrane dekoracje i zwykłe monety w pobliżu gracza. Mechanizm pomija m.in. obiekty nazwane, ukryte i powiązane z dźwiękiem. Nie działa w trybach wyścigu, walk z bossami ani na platformach z obsługą stanów zapisu. Na CAFTA Part 13 obejmuje 4217 dekoracji i 294 monety. Po powrocie gracza animacja dekoracji może zacząć się od początku.

W PPSSPP porównano wskazania sterty przy wpisie `level: world started`. Każdy wiersz dotyczy tej samej wersji danych i dekodera przed i po zmianie silnika.

| Profil PSP | Wcześniej | Po zmianie |
| --- | ---: | ---: |
| 32 MB, 33%, MPG | odrzucony WWD | 14 424 KiB |
| 64 MB, 33%, MPG | 24 831 KiB | 14 424 KiB |
| 64 MB, profil PSP z FFmpeg | 39 207 KiB | 27 950 KiB |

W osobnej próbie gotowej paczki PSP-1000 z podzieloną grafiką pomocy start wymagał 14 446 KiB. Największy z 12 odczytów po starcie wyniósł 14 805 KiB. W dłuższej próbie z ruchem i skokami w ciągu 110 sekund od startu zebrano 23 odczyty. Najwyższy wyniósł 14 834 KiB. Log nie zawierał błędu braku pamięci. Przy pierwszym pomiarze liczba aktywnych obiektów na profilu 64 MB z MPG spadła z 6501 do 1990. Pozostały wcześniejsze problemy z 9 obiektami CustomLogic, 36 błędami wykrywania podłoża i warstwą Cave Background. Test nie potwierdza przejścia całej planszy ani stabilności na fizycznej konsoli.

W kampanii na profilu PSP-1000 uruchomiono 14 z 14 poziomów, po trzy pomiary po starcie. Użycie sterty przy starcie spadło o 35–507 KiB w zależności od poziomu. Wcześniejsze zgłoszenia błędów wykrywania podłoża na poziomach 3, 5 i 8 pozostały.

W PCSX2 na PS2 z paczkami MPG i FFmpeg uruchomiono poziomy 1, 9 i 13. Wariant z FFmpeg przy starcie zużywał odpowiednio o 40, 224 i 424 KiB mniej. W Azaharze na profilu Old 3DS te same trzy poziomy wystartowały w wersji 3DSX. Zmiana zużycia sterty przy starcie wyniosła odpowiednio −3, −1 i +16 KiB. Na tym etapie nie potwierdzono istotnej oszczędności na 3DS. Paczka zawiera także CIA, którego instalacji nie sprawdzano.

Na Windows x64 porównano dane po odczycie 640 własnych plansz i 14 poziomów kampanii. Warianty standardowy i oszczędny zwróciły zgodne wyniki z poprzednią wersją. W wariancie oszczędnym dla CAFTA Part 13 szczyt alokacji przez `new` spadł z 9 553 848 do 4 918 108 bajtów. Pomiar obejmuje sam odczyt WWD, pomija bufor pliku wejściowego i alokacje C w miniz. Po zwolnieniu każdego WWD licznik alokacji wracał do poziomu wyjściowego.

### Przygotowanie paczki MPG dla Windows

Dołączona do konwertera paczka PSP MPG ma poprawioną pomoc w pauzie. Dwie wersje językowe schematu sterowania są podzielone na pięć fragmentów po 120 × 240 pikseli. W miejscu dynamicznego składu tekstu na tych dwóch ekranach używane są statyczne grafiki PlayStation PL/EN. Menu główne zachowuje dotychczasowe obrazy. Sam EXE nie modyfikuje przekazanych paczek ZIP.

Aby przygotować taką paczkę z oryginalnego artefaktu MPG, użyj PowerShell w Windows. Ścieżka docelowa musi być nowa.

```powershell
./tools/prepare_psp_help.ps1 -Source ./reclaw-psp-mpg.zip -Destination ./packages/reclaw-psp-mpg.zip
```
