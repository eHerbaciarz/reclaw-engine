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

Silnik `e010bad1`, konwerter `d6ecd4f7`. W sprawdzonym CLAW.REZ zachowano 13 228 wpisów. Profil podstawowy PSP-1000 zmniejszył 9004 grafiki i 510 WAV. Rozmiar pliku spadł ze 118,2 do 82,4 MiB. Wariant z większą liczbą szczegółów zajmuje 84,7 MiB. Program sprawdza wpisy po przebudowie i zapisuje sumy SHA-256 w raporcie.

| Emulator i wariant | Start kampanii | Najwyższy odczyt sterty przy starcie |
| --- | ---: | ---: |
| PPSSPP, PSP-1000, MPG | 14/14 | 14 460 KiB na poziomie 13 |
| PPSSPP, PSP-1000, MPG, więcej szczegółów | 14/14 | 14 652 KiB na poziomie 13 |
| PCSX2, PS2 FFmpeg | 14/14 | 19 650 KiB na poziomie 13 |
| Azahar, Old 3DS, 3DSX | 14/14 | 26 584 KiB na poziomie 9 |

Każdy poziom uruchamiano oddzielnie z pominięciem menu. Po rozpoczęciu rozgrywki zebrano co najmniej trzy próbki pamięci na PSP, dwie na PS2 i jedną na 3DS. Odczyty obejmują stertę raportowaną przez silnik. Na poziomach 3, 5 i 8 powtórzyły się znane z oryginalnych danych błędy wykrywania podłoża. W osobnym teście wariant PSP-1000 z FFmpeg wyczerpał pamięć na poziomach 9 i 13.

Dodatkowo w PPSSPP wczytano poziomy 9 i 13 z menu zapisu w profilu z większą liczbą szczegółów. Pomoc w pauzie otworzyła się i gra działała po powrocie. W podstawowym profilu sprawdzono w ten sposób poziom 13. Testy opierają się na logach. Nie sprawdzono wizualnie jakości obrazu, przejścia całych plansz ani działania na fizycznych konsolach.

### Własne plansze

Przetworzono 640 plansz i potwierdzono zachowanie WWD oraz 968 skryptów Lua. Raport podaje rozmiar największego bloku danych WWD według nagłówka w polu `custom.largest_wwd_block_bytes`. Silnik podczas rozpakowywania potrzebuje miejsca także na warstwy, obiekty i tekstury.

- Na PSP-1000 w profilu z większą liczbą szczegółów z menu wystartowała Dark Prison.
- PSP-1000 odrzuciła CAFTA Part 13 jako nieprawidłowy plik podczas próby z profilem podstawowym i pierwotną paczką MPG. Ten sam WWD został przyjęty na PSP z 64 MB. Sam blok po rozpakowaniu ma 4 650 600 bajtów. Przyczyny błędu walidacji nie ustalono jednoznacznie.
- Na emulowanej PSP z 64 MB CAFTA Part 13 wystartowała w dwóch wersjach. Ostatnie odczyty sterty wyniosły 24 657 KiB przy 33% i MPG oraz 39 497 KiB w profilu PSP z FFmpeg. Obie wersje zgłosiły 9 niewczytanych obiektów CustomLogic, 36 błędów wykrywania podłoża i nierozpoznaną warstwę Cave Background. Nie potwierdzono możliwości ukończenia planszy.

### Przygotowanie paczki MPG dla Windows

Dołączona do konwertera paczka PSP MPG ma poprawioną pomoc w pauzie. Dwie wersje językowe schematu sterowania są podzielone na pięć fragmentów po 120 × 240 pikseli. W miejscu dynamicznego składu tekstu na tych dwóch ekranach używane są statyczne grafiki PlayStation PL/EN. Menu główne zachowuje dotychczasowe obrazy. Sam EXE nie modyfikuje przekazanych paczek ZIP.

Aby przygotować taką paczkę z oryginalnego artefaktu MPG, użyj PowerShell w Windows. Ścieżka docelowa musi być nowa.

```powershell
./tools/prepare_psp_help.ps1 -Source ./reclaw-psp-mpg.zip -Destination ./packages/reclaw-psp-mpg.zip
```
