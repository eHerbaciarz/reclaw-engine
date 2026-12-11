# Bossowie – porównanie z oryginałem (CLAW.EXE + CrazyHook)

Pomiary: oryginał pod Wine (`scripts/original`), te same ruchy Clawa co testy
`tests/physics/16-23` i `tests/bossintro`. ReClaw: build bez Box2D (`tiles5`).

## Wstęp (BossStager, CLAW.EXE 0x4913d0) – przeniesiony (808f6069)

Stany 0x1f43–0x1f48, potem tytuł 0x1f40–0x1f44; flaga walki `[0x53b0f8]`:
1 = wstęp, 2 = walka (Claw i większość bossów działa dopiero przy 2).

| krok | oryginał |
|---|---|
| dotknięcie stagera (0x1f43) | pasek zdrowia bossa, kamera do bossa (jego X, Y), 950 ms |
| 0x1f46 | kwestia bossa (`LEVEL_STAGING_ENEMY`), długość + 100 ms |
| 0x1f48 | kamera do Clawa, 850 ms |
| 0x1f45 | kwestia Clawa (`LEVEL_STAGING_CLAW`), długość + 100 ms |
| 0x1f47 | 200 ms |
| 0x1f40/41 | tytuł `LEVEL_BOSSNAME` z 220 px nad ekranem do 160 px, 200·dt/1000 px na klatkę (całe piksele: 3 px, 180 px/s) |
| lądowanie | wstrząs 750 ms, `GAME_SDPT2` + `LEVEL_DEFEAT`, 1,5 s |
| 0x1f42 | w prawo 600·dt/1000 px na klatkę do 1,5 szerokości ekranu (640 px od środka) |
| 0x1f44 | flaga = 2: walka, Claw może się ruszać |

Bossowie w czasie wstępu (pomiar): LaRaux gra IDLE.ANI (3 s stania + zaczepka)
i rusza 4,4–7,8 s po wylądowaniu Clawa; Katherine ~1,5 s; Wolvington ~0,3 s;
pozostali dopiero przy fladze 2.

## LaRaux (L2)

Klasa C++ (new 0x4a0, konstruktor 0x480cb0, vtable 0x510be8) na wspólnej klasie
przeciwnika (konstruktor 0x40e5c0) – większość zachowania (chód, ciosy, odskok)
jest w klasie bazowej, LaRaux nadpisuje 4 metody (0x481210, 0x481600, 0x481810,
0x481920) i ustawia parametry: życie 100, obrażenia 5, pary (zasięg, szansa)
(500, 20), (300, 20), (150, 20), (100, 20), szansa bloku `[0x30c]` = 100.
0x481600: przy ciosie losuje dźwięk (`LEVEL_STAB`/`STAB2`/`STAB3`) i, gdy Claw
atakuje, blokuje zależnie od odległości `[0x3ec]`: <100, 100–200, 200–500 px.

Pomiar, 3 walki po 40 s (te same ruchy Clawa):

| | oryginał | ReClaw (11.12) |
|---|---|---|
| ciosy | 32–46 % czasu | 36 % |
| chód | 25–38 % | 50 % |
| odskok w tył | 1–4 razy | 1 raz |
| trafienia LaRaux | 0–6 (100 → 65 najwyżej) | ok. 10 (100 → 50) |
| trafienia Clawa | 14–17 | ok. 10 |

Wniosek: LaRaux w ReClaw jest wyraźnie łatwiejszy niż w oryginale.

## Do zrobienia

- Klasa bazowa przeciwnika z CLAW.EXE (stany jako wskaźniki na metody w `[obj+4]`,
  mapa stanów 0x53a888): chód, decyzja o ciosie / bloku / odskoku – wspólna dla
  LaRaux, Katherine, Wolvingtona i zwykłych przeciwników.
- Katherine: w ReClaw stoi i bije w miejscu; w oryginale chodzi tam i z powrotem.
- Pozostali bossowie: pomiary jak dla LaRaux.
- Wstęp w ReClaw kończy się 0,2–0,3 s wcześniej niż w oryginale – do znalezienia.
