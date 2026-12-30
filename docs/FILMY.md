# Zremasterowane filmy

Filmy z `CLAW.FEC` można podmieniać pojedynczo plikami w folderze `movies/`
ReClaw (np. `sd:/switch/reclaw/movies/`, na Steam Decku `ReClaw/movies/`,
w PortMasterze `ports/reclaw/movies/`).

Kolejność szukania dla filmu nr XX (numeracja jak na stronie „Odtwórz film”,
`00`–`09`):

1. `movies/movie_XX.mp4` – H.264 + AAC (wersje z FFmpeg, tabela niżej),
2. `movies/movie_XX.avi` – Xvid (MPEG-4 ASP) + MP3, jak odtwarza Crazy Hook (wersje z FFmpeg),
3. `movies/movie_XX.mpg` – MPEG-1 + MP2 (każda wersja),
4. oryginał z `CLAW.FEC`.

Pliki mogą leżeć w folderze języka: `movies/<język>/` (wielkość liter bez
znaczenia, np. `movies/PL/`, `movies/EN/`, `movies/JP/`). Najpierw szukany jest
folder języka filmów z Opcje → Język (albo języka gry), potem sam `movies/`,
na końcu oryginał z `CLAW.FEC`. Dodatkowy folder `movies/RU-BOOTLEG/` (dawniej `RU-ALT`, dalej działa) to
„Russian Bootleg” – osobna pozycja w przełączniku Język filmów.

Działają też nazwy z Crazy Hooka: `CLAW0.avi` … `CLAW8.avi` to filmy 1–9
(`CLAW0` – wstęp, `CLAW8` – zakończenie); film 0 (logo) zostaje z `CLAW.FEC`.
Brakujący plik (np. `RU/CLAW3.avi`) = oryginał z `CLAW.FEC`.
Uwaga: filmy Crazy Hooka mają inną długość niż oryginały (np. `CLAW3` 111 s
zamiast 141 s), więc napisy zrobione do oryginałów mogą się rozjechać.

Napisy jak dla oryginałów: `lang/<język>/subtitles/movies/movie_XX.srt`,
albo obok filmu: `movies/movie_XX_<język>.srt` (np. `movie_01_pl.srt`) lub
`movies/movie_XX.srt`. Widać je, gdy napisy są włączone w opcjach.
Obraz zachowuje proporcje filmu (czarne pasy, jeśli ekran ma inne).

## Format .mp4 (H.264 + AAC)

| | |
|---|---|
| Kontener | MP4 z faststart |
| Wideo | H.264 **Main**, level 3.1, 8 bit, yuv420p (inne formaty pikseli są odrzucane) |
| Rozdzielczość | 960×720 (4:3); remaster 16:9 najwyżej 1280×720 |
| Klatki | najwyżej 30 fps |
| Bitrate | CRF ok. 20, najwyżej 4 Mb/s |
| GOP | klatka kluczowa co 30, najwyżej 2 klatki B, najwyżej 3 referencyjne |
| Dźwięk | AAC-LC, stereo, 44,1 kHz, 160 kb/s |

```
ffmpeg -i wejscie.mov -vf "scale=960:720:flags=lanczos,fps=30,setsar=1" \
  -c:v libx264 -profile:v main -level 3.1 -pix_fmt yuv420p -preset slow -crf 20 \
  -maxrate 4M -bufsize 8M -g 30 -bf 2 -refs 3 \
  -c:a aac -b:a 160k -ar 44100 -ac 2 -movflags +faststart movie_01.mp4
```

## Format .avi (Xvid + MP3)

| | |
|---|---|
| Kontener | AVI |
| Wideo | MPEG-4 Part 2 (Xvid / DivX), yuv420p, bez QPEL i GMC |
| Rozdzielczość | 640×480 albo 960×720 (4:3); 16:9 najwyżej 1280×720 |
| Klatki | najwyżej 30 fps |
| Bitrate | ok. 2–3 Mb/s |
| GOP | klatka kluczowa co 30, najwyżej 2 klatki B |
| Dźwięk | MP3, stereo, 44,1 kHz, 128–192 kb/s |

```
ffmpeg -i wejscie.mov -vf "scale=640:480:flags=lanczos,fps=30,setsar=1" \
  -c:v libxvid -q:v 4 -g 30 -bf 2 -pix_fmt yuv420p -vtag XVID \
  -c:a libmp3lame -b:a 160k -ar 44100 -ac 2 movie_01.avi
```

## Format .mpg (MPEG-1 + MP2)

| | |
|---|---|
| Kontener | MPEG-PS (`-f mpeg`) |
| Wideo | MPEG-1, yuv420p |
| Rozdzielczość | 960×720 (4:3); 16:9 najwyżej 1280×720 |
| Klatki | najwyżej 30 fps |
| Bitrate | ok. 5–6 Mb/s, najwyżej 8 Mb/s |
| GOP | klatka kluczowa co 15, najwyżej 2 klatki B |
| Dźwięk | MP2, stereo, 44,1 kHz, 192–224 kb/s |

```
ffmpeg -i wejscie.mov -vf "scale=960:720:flags=lanczos,fps=30,setsar=1" \
  -c:v mpeg1video -b:v 6M -maxrate 8M -bufsize 2M -g 15 -bf 2 -pix_fmt yuv420p \
  -c:a mp2 -b:a 192k -ar 44100 -ac 2 -f mpeg movie_01.mpg
```

Długość filmu jak w oryginale (co do klatki), żeby pasowały napisy.

## Które wersje co odtwarzają

W kompilacjach konsolowych CI sprawdza rozmiar tablic transformacji FFmpeg.
W logu budowania szukaj `FFmpeg transform BSS`, a w `reclaw.log` wpisu
`Remastered movie:` z czasem dekodowania i wyświetlania. W razie braku kanału
miksera lub przepełnienia kolejki dźwięku odtwarzanie trwa bez dźwięku.

| Wersja | .mp4 / .avi | .mpg | uwagi |
|---|---|---|---|
| Switch, PS4, Steam Deck, PC | tak | tak | |
| Android | tak | tak | arm64-v8a, armeabi-v7a, x86_64 |
| PortMaster (aarch64) | tak | tak | słabsze układy (RK3326) – do sprawdzenia |
| PS3 | tak (test) | tak | jeden rdzeń PPU |
| Wii U, PS Vita, 3DS | tak (test) | tak (test) | |
| PS Classic | tak (test) | tak | ARM 32-bit |
| Wii, PSP | tak (test) | tak | ograniczona pamięć; zalecane 320×240, test na urządzeniu |
| PS2, Dreamcast | tylko pakiety `-ffmpeg.zip` | tak (test) | zalecane 320×240, zacznij od krótkiego filmu |

### Testy PS2 i Dreamcasta

W workflow `ReClaw ports` wybierz `lowmem_movies` lub wypchnij commit
z prefiksem `[lowmem]`, który zmienia plik obserwowany przez workflow.
Znacznik `[lowmem]` na końcu opisu commitu dołącza te paczki do pełnej serii CI.
Oba warianty testowe są dostępne jako artefakty CI. Ten tryb pomija publikację
i pozostawia domyślne paczki MPG na gałęziach testowych.
Tablice obejmują rozmiary do 8192 punktów na PS2 i Dreamcaście oraz do 65536
na pozostałych konsolach. Limit 1 MiB w CI dotyczy trzech obiektów transformacji.
Pamięć na kod, pozostałe dane FFmpeg i dekodowane klatki trzeba mierzyć osobno.

Sprawdź start do menu, pełne odtworzenie i pominięcie MP4 oraz AVI, a potem
wczytanie poziomu 1. Na Dreamcaście dodaj pliki do `disc/movies/` przed utworzeniem
obrazu GDI. Sprawdź również start z pustym folderem filmów.


Gdy konsola nie nadąża, gra opuszcza klatki obrazu (dźwięk gra dalej),
a w `save/reclaw.log` pojawia się ostrzeżenie „Remastered movie played late”.

## Budowanie z obsługą .mp4 / .avi

`scripts/build_ffmpeg_min.sh <platforma> <prefix>` buduje minimalne FFmpeg
(tylko demuxery MP4 / AVI i dekodery H.264, AAC, MPEG-4, MP3; LGPL). Potem:
- CMake: `-DRECLAW_FFMPEG=<prefix>` (albo zmienna środowiskowa `RECLAW_FFMPEG`),
- Switch: `make RECLAW_FFMPEG=<prefix>`.
Bez tego wersja odtwarza tylko `.mpg`.
