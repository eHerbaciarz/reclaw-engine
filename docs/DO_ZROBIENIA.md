# Do zrobienia (na później)

Pomysły i poprawki odłożone na później – do decyzji MK.

## Tryby bossów

- **Mignięcie menu między bossami.** W „Paruj i kontruj” (następny boss)
  i w treningu („Walcz ponownie”, „Wybierz innego bossa”) zmiana poziomu idzie
  przez menu główne (`EventData_Enter_Menu` → menu → `BossModes::OnMenu()` →
  ładowanie poziomu), bo bezpośrednie przejście poziom → poziom nie jest
  w silniku sprawdzone (`VResetLevel` przetwarza zdarzenia w środku obsługi
  zdarzenia, `UnloadLevel` ma `assert`, że nie wolno go wołać w trakcie).
  Skutek: na moment widać menu główne (i może ruszyć jego muzyka), zanim
  pojawi się ekran ładowania.
  Propozycja: zostawić tę samą drogę, ale gdy czeka następny boss
  (`g_PendingLevel` / `g_PendingList`), nie budować i nie rysować menu
  ani nie puszczać jego muzyki – na tę klatkę czarny ekran, potem od razu
  ekran ładowania. Kilka linijek w `BaseGameLogic::VChangeState(GameState_Menu)`
  i `HumanView::EnterMenuDelegate`.

## Słabsze konsole (PS Vita, 3DS)

- **Zremasterowane filmy** – odtwarzacz `movies/movie_XX.mp4` / `.mpg`
  gotowy (30.10, `docs/FILMY.md`); na Vicie i 3DS celowo wyłączony.
  Do sprawdzenia na konsolach, gdy będą filmy (wydajność .mp4 i .mpg).
- **Zapis stanu i cofanie** – do sprawdzenia na Vicie i New 3DS; jeśli
  za wolne, wyłączyć w `Platform::SupportsSaveStates()` (w alfie wyłączone –
  działa tylko z `experimental=1`).
- Paczki `reclaw.vpk` / `reclaw.3dsx` do testów – zbudować dopiero na
  sygnał MK (po kolejnych poprawkach).

- **Mały soundfont i próbki 16-bitowe (6.11, na razie tylko PS3 i 3DS).**
  Przy pierwszym uruchomieniu gra czyta muzykę z REZ (wszystkie .XMI),
  zapisuje, których instrumentów i nut używa, i robi z `music/soundfont.sf3`
  mały `music/soundfont_small.sf2` (próbki dekodowane po jednej,
  `Audio/Native/SoundFontTrim.cpp`). TinySoundFont trzyma próbki w 16 bitach
  (`TSF_SAMPLES_INT16`) zamiast w floatach. Gdy sprawdzi się na PS3 i 3DS –
  włączyć też na pozostałych (Vita, Switch, PS4, PortMaster…): wystarczy
  dopisać platformę w `RECLAW_SMALL_SOUNDFONT` (SDL2MixerSystem.cpp)
  i przy `SoundFontTrim::CollectUsage()` (BaseGameApp.cpp).

## Android

- APK do zbudowania przez GitHub Actions (`.github/workflows/ports.yml`, zadanie
  `android`) po wypchnięciu do reclaw-engine – tu nie ma dostępu do SDK/NDK.
  Sterowanie dotykowe (UserInterface/TouchPad) gotowe, nieprzetestowane.

## Języki

- Zmiana języka działa po ponownym uruchomieniu gry. Na później:
  na Switchu automatyczny restart przez Homebrew Menu (`envSetNextLoad`),
  ewentualnie zmiana od razu w menu (przeładowanie CLAW.REZ – ryzykowne).

## Rozgrywka

- (28.11) Rzut beczką jest już zrobiony według CLAW.EXE (27.11, db08b6c): trzymanie
  przycisku do 3 s, 200 + 3·siła px/s w przód i 600 + 2·siła px/s w górę,
  grawitacja 2000 px/s², wybuch przy uderzeniu; animacje lift / lift2 / liftwalk /
  throw / ducklift z oryginału. Zgłoszenie z 30.10 było sprzed tej zmiany –
  do sprawdzenia w porównaniu z oryginałem (`docs/FIZYKA_ORYGINALU.md`).

## Wcześniej odłożone

- Bossowie i poziom 14 (Omar, kameleony, tygrysy, lawa): zrobione według CLAW.EXE (27–28.11).
- Wersja przeglądarkowa (Emscripten) – zbudować i sprawdzić przed PR-ami do claw-web.
- Ikony portów: gotowe (31.10) – ikona Herbaciarza (pazur na mapie), `platform/icon/reclaw-icon.png`, `scripts/make_platform_icons.py`.
- 3DS: obracający się baner w menu HOME – własna animacja (scripts/make_3ds_banner.py), do sprawdzenia na konsoli.
