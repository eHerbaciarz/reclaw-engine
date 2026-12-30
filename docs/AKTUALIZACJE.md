# ReClaw - aktualizacje i filmy

## Automatyczne sprawdzanie przy uruchomieniu

W wydaniu 0.5 alpha automatyczne sprawdzanie aktualizacji jest wyłączone.
Tylko gałąź `claw-experimental` ma wartość `1` w pliku
`platform/startup-updates.txt`. W `claw-main` i `claw-codex` obowiązuje `0`.

Poniższy opis dotyczy wersji eksperymentalnej. Gra sprawdza wyłącznie opublikowane publiczne wydania GitHub oznaczone jako
**Pre-release**, z tagiem takim jak `v0.4.1-alpha`. Nie pobiera buildów z gałęzi,
wydań stabilnych ani wersji roboczych (draft). Sprawdzenie odbywa się przy
uruchomieniu aplikacji; w menu gry nie ma przycisku aktualizacji. Gracz wybiera
instalację lub pominięcie. Brak internetu, brak nowszego wydania lub błąd
sprawdzania nie uniemożliwia uruchomienia gry.

CI zapisuje czas commita w kompilacji, a workflow Release umieszcza dane
poszczególnych plików w niewidocznych komentarzach Markdown w opisie wydania:
`<!-- reclaw-build:<czas Unix> <nazwa pliku> sha256:<suma> -->`.
Nazwy plików pozostają czytelne. Updater dopasowuje nazwę i SHA-256,
porównuje czas kompilacji i obsługuje również starsze etykiety `reclaw-build:`.
Wydania bez poprawnych metadanych są pomijane przez automatyczny updater;
kompilacje lokalne bez informacji o commicie nie proponują aktualizacji.

| Platforma | Mechanizm po potwierdzeniu |
| --- | --- |
| Android | Pobiera APK, weryfikuje sumę, identyfikator, versionCode i podpis; przekazuje pakiet do systemowego instalatora. |
| PS Vita | Pobiera VPK do `ux0:data/reclaw/reclaw.vpk`; instalacja w VitaShell po zamknięciu gry. |
| Nintendo 3DS | Rozpoznaje 3DSX lub CIA na podstawie sposobu uruchomienia; podmienia 3DSX w standardowym katalogu lub pobiera CIA do instalacji w FBI. |
| Nintendo Wii | Automatically checks at startup and replaces `boot.dol` in the active SD/USB application folder; backup is `boot.dol.bak`. Experimental (Wii TLS port). |
| Nintendo Switch | Podmienia `/switch/reclaw/reclaw.nro`; uruchom ponownie grę. |
| Wii U | Podmienia `fs:/vol/external01/wiiu/apps/reclaw.wuhb`; uruchom ponownie grę. |
| PSP | Przy włączonym Wi-Fi korzysta z zapisanego profilu sieci. Pobiera pełną paczkę ZIP; po wyjściu z gry rozpakuj ją na kartę i zachowaj własne zapisy oraz ustawienia. |
| Windows | Uruchom `ReClaw.exe` (launcher). Sprawdza i instaluje pliki, gdy silnik `openclaw.exe` jest zamknięty. |
| Linux | Uruchom `run.sh`; launcher sprawdza wydanie i aktualizuje paczkę przed uruchomieniem silnika. |
| macOS (ARM64 i Intel, macOS 14+) | Uruchom `ReClaw.app`; launcher zamienia cały podpisany pakiet aplikacji i zachowuje kopię. |
| macOS legacy (10.15/11+) | Bez aktualizatora startowego; aktualizacja manualna. |
| PS2, Dreamcast | Poza zakresem. |

Przy bezpośrednio podmienianych plikach konsolowych updater zachowuje `.bak`.
Windows i Linux tworzą kopie zmienionych plików w `.reclaw-backups` i zachowują
katalogi `data`, `save`, `custom`, `movies` oraz istniejący `config.xml`.
Aktualizacja macOS zachowuje poprzednią aplikację obok nowej jako `.bak-*`;
dane gracza pozostają w `Documents/ReClaw`.

## Nintendo Wii (experimental)

The build uses pinned wii-curl, mbedTLS and libwiisocket packages from AndrewPiroli/wii-curl. Certificate and SHA-256 verification remain enabled. The upstream Wii TLS port uses a non-cryptographic hardware entropy approximation; do not treat it as equivalent to desktop TLS. Real hardware networking and integrity tests are required before public deployment.

## Android

CI wykorzystuje istniejące sekrety `RECLAW_ANDROID_JKS` i
`RECLAW_ANDROID_PASSWORD` (alias `reclaw`). CI podpisuje APK po kompilacji
oraz sprawdza jego odcisk certyfikatu, identyfikator pakietu i numer wersji.
Brak klucza lub hasła zatrzymuje budowę publicznego APK. `versionCode` jest obliczany z czasu commita (sekundy od 2020 r.), dzięki czemu jest wyższy od starszych APK, które używały numeru uruchomienia CI.

## Testy

`python -m unittest discover -s tests/updater -v` sprawdza mechanizm aktualizacji
komputerowej i startowej. Workflow `updater-tests.yml` sprawdza też logikę wyboru
wydania w C++ i Javie. Test kompilacji i instalacji na urządzeniach wymaga ich SDK
oraz urządzeń lub odpowiednich emulatorów.

## Aktualizator komputerowy

Uruchom ReClaw-Update.exe w Windows lub `python3 tools/reclaw_update.py` z Pythonem 3.9+ i Tk na komputerze. Zamknij grę przed zmianami. Wybierz platformę i katalog. Przy kartach wybierz katalog główny woluminu, np. E:\.

| Platforma | Co robi aktualizator | Co dalej |
| --- | --- | --- |
| PS Vita | Zapisuje vpk/reclaw.vpk na podłączonym ux0 | Zainstaluj VPK na Vicie |
| 3DS (3DSX) | Podmienia 3ds/reclaw/reclaw.3dsx | Uruchom przez Homebrew Launcher |
| 3DS (CIA) | Zapisuje cias/reclaw.cia | Zainstaluj CIA na 3DS |
| Switch | Podmienia switch/reclaw/reclaw.nro | Uruchom z karty |
| Windows x64, Linux x64 | Aktualizuje pliki w katalogu z ReClaw.exe lub openclaw | Użyj przycisku „Graj na komputerze” |

Na 3DS wybierz wariant odpowiadający używanej instalacji. Pliki VPK i CIA na karcie mówią tylko o wersji pobranego pakietu. Program nie odczytuje wersji zainstalowanej w systemie konsoli. Przed wyjęciem karty poczekaj na zakończenie operacji i bezpiecznie odłącz nośnik.

## Wybór wersji

- Aby zachować gałąź multiplayer, wybierz „Zastosuj lokalną paczkę” i wskaż folder ReClaw-a40cfad z archiwami i SHA256SUMS.txt. Używaj zaufanego zestawu plików.
- „Sprawdź wydania” pobiera listę GitHub Releases z eHerbaciarz/reclaw-engine. Program uwzględnia wyłącznie publiczne Pre-release z tagiem zaczynającym się od v i cyfry. Wydanie może pochodzić z innej gałęzi. Sprawdź opis i uzgodnij wersję z drugim graczem.
- Sprawdzanie przy starcie dotyczy aktualizatora. Instalacja wymaga potwierdzenia. Przy konsolach aktualizator porównuje sumę pliku na karcie z sumą publikacji. Na komputerze porównuje zawartość po pobraniu. Pobrania trafiają do ~/.reclaw-downloads. Przerwane pobieranie ponów tym samym przyciskiem.
- Kopie zmienianych plików trafiają do .reclaw-backups w wybranym katalogu. „Cofnij zmianę” przywraca ostatni zestaw plików tej platformy. Jeżeli wcześniej pakietu nie było, cofnięcie usuwa nowy plik. Przy CIA i VPK trzeba ponownie zainstalować poprzedni pakiet na konsoli. Zachowaj jego kopię.
- Aktualizacja omija katalogi data, custom, movies i save oraz istniejący config.xml. Przy pierwszej instalacji przygotuj wcześniej katalogi i dane zgodnie z instrukcją gry.

## Własne źródła filmów

Zapisz movies.json obok programu lub skryptu. Podaj adresy HTTPS do plików, które możesz pobierać, rozmiar w bajtach i pełne SHA-256. Poniższe wartości są przykładowe.

```json
{
  "pl": {
    "movie_01.mpg": {
      "url": "https://example.org/pl/movie_01.mpg",
      "size": 12345678,
      "sha256": "wstaw 64 małe znaki szesnastkowe"
    }
  }
}
```

Dla wersji angielskiej użyj klucza en. Wybierz język w programie i kliknij „Sprawdź i pobierz brakujące filmy”. Program obsługuje movie_00 do movie_09 z rozszerzeniem mpg, mp4 lub avi. Dobierz kodek do urządzenia według FILMY.md. Pliki trafiają do movies/pl lub movies/en w katalogu gry. Program porównuje tylko pliki z listy i zachowuje istniejące pliki o innej sumie. Ustaw ten sam język filmów w grze.
