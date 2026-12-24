#!/bin/bash
# Creates the ReClaw folder layout in <dir> for release packages (the game
# creates the same folders on its first start):
#   data/  movies/  custom/  lang/{pl,en}/{subtitles/movies,subtitles/dialogue,menu}/  save/
# Usage: scripts/make_reclaw_tree.sh <dir>
set -e
DIR="$1"
[ -n "$DIR" ] || { echo "usage: $0 <dir>"; exit 1; }
for d in data/pl data/en movies save; do mkdir -p "$DIR/$d"; done
if [ "${2:-}" != portable ]; then
  mkdir -p "$DIR/custom"
  for l in pl en; do
    mkdir -p "$DIR/lang/$l/subtitles/movies" "$DIR/lang/$l/subtitles/dialogue" "$DIR/lang/$l/menu"
  done
fi
printf '%s\n' 'Skopiuj tutaj CLAW.REZ z polskiej wersji gry. Opcjonalnie dodaj CLAW.FEC.' > "$DIR/data/pl/README - COPY REZ HERE.txt"
printf '%s\n' 'Copy CLAW.REZ from the English game here. CLAW.FEC is optional.' > "$DIR/data/en/README - COPY REZ HERE.txt"
cat > "$DIR/data/README - COPY REZ HERE.txt" <<'EOF'
For one language, copy CLAW.REZ here. / Dla jednego języka skopiuj tutaj CLAW.REZ.
One folder per language of your copy of Claw (1997):
  data/en/  CLAW.REZ (+ CLAW.FEC with the movies) of the English release
  data/pl/  CLAW.REZ (+ CLAW.FEC) of the Polish release
An unpacked "Assets" folder works instead of CLAW.REZ. With two languages
choose one in Options > Language (applied on the next start).
Jeden folder na każdy język: data/pl/ - polskie wydanie, data/en/ - angielskie.
EOF
cat > "$DIR/movies/README.txt" <<'EOF'
Remastered movies: movie_01.mp4 / .avi / .mpg here or in a language folder
(movies/PL/, movies/EN/, movies/RU-BOOTLEG/ ...); Crazy Hook's CLAW0.avi .. CLAW8.avi
work as they are. Details: docs/FILMY.md.
Zremasterowane filmy: tutaj albo w folderze języka (movies/PL/ ...); pliki
CLAW0.avi .. CLAW8.avi z Crazy Hooka działają bez zmiany nazw.
EOF
if [ "${2:-}" != portable ]; then
cat > "$DIR/custom/README.txt" <<'EOF'
Custom levels (.WWD). / Własne poziomy (.WWD).
EOF
cat > "$DIR/lang/README.txt" <<'EOF'
lang/<code>/subtitles/movies/movie_01.srt        subtitles of the movies
lang/<code>/subtitles/dialogue/<sound path>.srt  what Claw and the enemies say
lang/<code>/menu/strings.txt                     texts of the port's menus
                                                 ("English text = translation")
Templates: scripts/subtitle_templates.py, scripts/make_lang_strings.py.
Missing files fall back to English (lang/en/).
EOF
fi
cat > "$DIR/save/README.txt" <<'EOF'
The game writes saves and settings here automatically. Back up this folder before upgrading.
Zapisy i ustawienia powstają automatycznie. Przed aktualizacją zrób kopię tego folderu.
Tu trafiają ustawienia, zapisy gry i dziennik błędów.
EOF
