# ReClaw Asset Converter

Program przygotowuje kopię własnego CLAW.REZ i opcjonalnych plansz WWD dla konsoli. Użyj silnika ReClaw z obsługą RCS1 (zmiana `e010bad1`). Starsze wydania mogą wyświetlać pomniejszone grafiki w złym rozmiarze.

## Windows

1. Rozpakuj cały katalog. Pozostaw archiwa silników ZIP w podkatalogu `packages` obok `ReClaw-Converter.exe`.
2. Uruchom program i wybierz konsolę. Dla PSP-1000 użyj `reclaw-psp-mpg.zip`. Ten wariant odtwarza MPG i nie obsługuje MP4 ani AVI.
3. Wskaż oryginalny plik CLAW.REZ. Sprawdź dobraną paczkę silnika. Puste pole ZIP oznacza utworzenie samych danych. Używaj zaufanych paczek. Program rozpoznaje układ plików, ale nie sprawdza wersji kodu w podanym ZIP.
4. Opcjonalnie wybierz jeden WWD albo wklej ścieżkę folderu z wieloma WWD. Zasoby planszy powinny być w sąsiednim podfolderze o tej samej nazwie bez rozszerzenia.
5. Wybierz miejsce zapisu i kliknij **Utwórz paczkę**. Program zakłada nowy katalog. Nie zapisuje zmian w oryginale. Domyślne miejsce to `Wyniki` obok programu.
6. Sprawdź raport `conversion.json`. Na PSP skopiuj katalog `PSP` z wyniku do głównego katalogu karty pamięci. Przed wymianą wcześniejszej instalacji zachowaj jej kopię wraz z `save`. Nie mieszaj wydania MPG z plikami FFmpeg. Filmy i własne zapisy przenieś osobno.

## Profile

Wartości określają procent szerokości i wysokości wybranych obrazów PID. Interfejs, drobne grafiki i obrazy z własną paletą pozostają w oryginale. Wymiary logiczne, położenie klatek i dane planszy pozostają bez zmian. Mniejsze grafiki tracą szczegóły. Obniżenie częstotliwości WAV ogranicza pasmo dźwięku.

| Profil | Otoczenie | Animacje | Dźwięki WAV | Katalog gry |
| --- | ---: | ---: | --- | --- |
| psp1000 | 33% | 33% | 11 025 Hz mono | PSP/GAME/RECLAW |
| psp | 75% | 100% | bez zmian | PSP/GAME/RECLAW |
| ps2 | 50% | 75% | 11 025 Hz mono | reclaw |
| dreamcast | 50% | 75% | 11 025 Hz mono | reclaw-dreamcast/disc |
| old3ds | 50% | 75% | bez zmian | 3ds/reclaw |
| new3ds | 75% | 100% | bez zmian | 3ds/reclaw |
| wii | 75% | 100% | bez zmian | apps/reclaw |
| original | 100% | 100% | bez zmian | reclaw |

Program zachowuje indeksy palety, zapisuje obraz PID w RLE, a oryginalne wymiary w polach RCS1. Wybrane WAV PCM są zapisywane jako 8-bitowe mono. Pliki z dodatkowymi znacznikami pętli i nieobsługiwane formaty pozostają bez zmian. Program kopiuje WWD, ANI, Lua i XMI. Dostępność mechanik i skryptów zależy od portu. W przypadku Dreamcast wynik wymaga jeszcze zbudowania obrazu płyty zgodnie z instrukcją portu.

## Uruchamianie ze źródeł

Python 3.10 lub nowszy. Do okna potrzebny jest Tkinter. Bez argumentów program otwiera okno. Przykład użycia z terminala w katalogu repozytorium

```text
python tools/reclaw_convert.py --profile psp1000 --rez "CLAW.REZ" --package "packages/reclaw-psp-mpg.zip" --custom "custom" --output "Wyniki/PSP-1000"
python -m unittest discover -s tests -p test_reclaw_convert.py
python -m PyInstaller --onefile --windowed --name ReClaw-Converter tools/reclaw_convert.py
```

Dwa ostatnie polecenia uruchamiają testy i budują EXE. Tylko budowanie wymaga PyInstaller. Opcje `--package` i `--custom` można pominąć. Profil `original` służy do kopiowania danych bez ZIP. Archiwum po konwersji nie jest przyjmowane jako źródło kolejnej konwersji.

## Wyniki kontroli

Testy dotyczą silnika `e010bad1` i konwertera `ebf289f7`. W sprawdzonym CLAW.REZ zachowano 13 228 wpisów. Profil PSP-1000 zmniejszył 9004 grafiki i 510 WAV. Rozmiar pliku spadł ze 118,2 do 82,4 MiB. Program sprawdza wpisy po przebudowie i zapisuje sumy SHA-256 w raporcie.

| Emulator i wariant | Wynik startu |
| --- | --- |
| PPSSPP, PSP-1000, MPG | Wszystkie 14 poziomów. Po trzy próbki pamięci po starcie każdego poziomu. |
| PPSSPP, PSP-1000, FFmpeg | Poziom 1 wystartował. Na 9 i 13 zabrakło pamięci. |
| PCSX2, PS2 FFmpeg | Poziomy 1, 9 i 13 wystartowały. |
| Azahar, Old 3DS, 3DSX | Poziomy 1, 9 i 13 wystartowały. |

Do porównania oryginału i konwersji użyto tego samego silnika MPG i emulowanej PSP z 64 MB, aby obie wersje mogły wczytać poziom 13. Najwyższy zarejestrowany odczyt sterty spadł z 28 704 do 14 437 KiB. Ostatnie próbki wykazały 3773 aktorów w obu wersjach. Tekstury zajęły odpowiednio 15 082 i 2632 KiB, a dźwięki 2311 i 577 KiB. Szczyt z logów obejmuje tylko odczyty sterty raportowane przez silnik.

W teście zbiorczym skonwertowano 640 plansz. Porównanie plików potwierdziło identyczną zawartość WWD i 968 skryptów Lua. Na Windows oryginał i konwersja CAFTA Part 13 osiągnęły po 6 sekundach ten sam punkt startowy i stan gracza. W obu logach wystąpiły te same błędy warstwy Cave Background i wykrywania podłoża. Nie sprawdzono przejścia plansz, CAFTA na PSP ani działania na fizycznych konsolach.
