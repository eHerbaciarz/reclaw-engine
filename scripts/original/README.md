# Oryginał (CLAW.EXE + CrazyHook) pod Wine – tester

Oryginalna gra uruchamiana na Linuksie bez ekranu (Wine 9 32-bit + Xvfb),
sterowana i logowana przez wtyczkę CrazyHooka (Lua), żeby porównywać ruch
z ReClaw klatka po klatce. Żadne pliki gry nie trafiają do repo.

Przygotowanie (raz):

1. Folder gry z CrazyHookiem (np. `CLAW-1.4.5.4`) skopiowany np. do `/tmp/orig/g`.
2. `ddraw.ini` (cnc-ddraw), sekcja `[ddraw]`: `fullscreen=false`, `windowed=true`,
   `renderer=gdi`, `maxfps=0`, `vsync=false`.
3. `RecLog.lua` do `Plugins\` gry.
4. `apt-get install wine wine32 xvfb` (z `dpkg --add-architecture i386`).

Uruchomienie: `run_original.sh SEKUNDY RL:1 -GOD` (argumenty CrazyHooka:
`RL:n` poziom, `POS:XxY` start Clawa, `-GOD`). Log: `reclog.txt` w folderze
gry, zrzut ekranu na końcu: `$SHOT`.

Uwaga: Wine trzeba odpalać z czystym środowiskiem (`env -i`) – przy bardzo
wielu zmiennych środowiska Wine 9 z Ubuntu kończy się „free(): invalid pointer”.

Pierwszy pomiar (11.12, poziom 1, prawo przez 2 s od startu): oryginał
idzie 26,5–27,5 px na 100 ms, po ok. 1,7 s rozpędza się do 29–34; ReClaw
(Box2D i bez Box2D) 26,1 px na 100 ms, potem 30–32. Y w ReClaw o 4,9 px
większe (inny punkt odniesienia postaci), spadek z półki w tym samym czasie.
