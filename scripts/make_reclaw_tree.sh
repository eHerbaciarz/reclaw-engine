#!/bin/bash
# Creates the ReClaw folder layout in <dir> for release packages (the game
# creates the same folders on its first start):
#   data/  movies/  custom/  lang/{pl,en}/{subtitles/movies,subtitles/dialogue,menu}/  save/
# Usage: scripts/make_reclaw_tree.sh <dir>
set -e
DIR="$1"
[ -n "$DIR" ] || { echo "usage: $0 <dir>"; exit 1; }
for d in data movies save; do mkdir -p "$DIR/$d"; done
if [ "${2:-}" != portable ]; then
  mkdir -p "$DIR/custom"
  for l in pl en; do
    mkdir -p "$DIR/lang/$l/subtitles/movies" "$DIR/lang/$l/subtitles/dialogue" "$DIR/lang/$l/menu"
  done
fi
cat > "$DIR/data/README - COPY REZ HERE.txt" <<'EOF'
Copy CLAW.REZ from your copy of Claw (1997) here (about 100 MB).
Optional: CLAW.FEC (the movies) here too.
If your release has the game unpacked, copy its "Assets" folder here (and
"Sounds", if there is one) instead. The game's language is recognised by itself.

Skopiuj tutaj CLAW.REZ ze swojej kopii gry Claw (1997), około 100 MB.
Opcjonalnie: tutaj też CLAW.FEC (filmy).
Jeśli Twoje wydanie ma grę rozpakowaną, skopiuj tu folder "Assets" (i "Sounds",
jeśli jest). Język gry rozpoznawany jest sam.

Two languages of the game / dwa języki gry: data/en/CLAW.REZ, data/pl/CLAW.REZ
(make the folders yourself / foldery załóż samodzielnie).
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
