#!/usr/bin/env python3
# ReClaw - automatyczny test wlasnych poziomow (folder CUSTOM oryginalu).
#
# Kazdy poziom .WWD jest wczytywany w ReClaw, Claw przez ok. 15 s gry biega i skacze
# (niesmiertelny), a na koniec trafia teleportem na mete (mapa / flaga). Wynik:
#   logs\custom-levels\wyniki.csv   jeden wiersz na poziom (otwiera sie w Excelu)
#   logs\custom-levels\*.log        logi poziomow, ktore nie przeszly
# Przerwany test mozna uruchomic ponownie - sprawdzone poziomy sa pomijane
# (od nowa: dopisz --od-nowa).
#
# Uzycie: custom-levels-test.bat [--build experimental] [--fizyka box2d|tiles5]
#                                [--ile 3] [--od-nowa] [fragment nazwy ...]
# Zapisy gry nie sa zmieniane (RECLAW_NO_SAVES). Tylko biblioteka standardowa Pythona 3.

import argparse
import concurrent.futures
import csv
import os
import re
import subprocess
import sys

TU = os.path.dirname(os.path.abspath(__file__))
FOLDER = os.path.dirname(TU)
POLA = ["Poziom", "Wynik", "Meta", "Brakujace obiekty", "Ostatni wpis"]

SCENARIUSZ = """wait 1500
custom {plik}
waitplay
@5 cmd invulnerable
@20 log 250
@40 down Right
{skoki_prawo}
@450 up Right
@460 down Left
{skoki_lewo}
@700 up Left
@750 tpend
@950 mark KONIEC
@960 quit
"""


def scenariusz(plik):
    prawo = "\n".join("@%d tap Space 300" % k for k in range(90, 450, 60))
    lewo = "\n".join("@%d tap Space 300" % k for k in range(500, 700, 60))
    return SCENARIUSZ.format(plik=plik, skoki_prawo=prawo, skoki_lewo=lewo)


def znajdz_custom(game):
    """Foldery Custom, w ktorych szuka ReClaw: obok gry i w data\\<jezyk>."""
    kandydaci = [game, os.path.join(game, "data")]
    data = os.path.join(game, "data")
    if os.path.isdir(data):
        kandydaci += [os.path.join(data, d) for d in sorted(os.listdir(data))]
    wynik = []
    for k in kandydaci:
        if os.path.isdir(k):
            wynik += [os.path.join(k, d) for d in os.listdir(k)
                      if d.lower() == "custom" and os.path.isdir(os.path.join(k, d))]
    return wynik


def ocen(tekst, kod):
    """(wynik, meta, brakujace obiekty, ostatni wpis)"""
    brak = ", ".join(sorted(set(re.findall(r"NOT LOADED: (\S+)", tekst))))
    linie = [l for l in tekst.splitlines() if l.strip()]
    koniec = "> quit" in tekst
    if "[autoplay]" not in tekst:
        wynik = "test nie ruszyl"
    elif re.search(r"\[autoplay\] custom level .* not found", tekst):
        wynik = "nie znaleziono pliku"
    elif kod == "czas":
        wynik = "za wolny / zawieszony"
    elif koniec:
        wynik = "dziala" if kod == 0 else "dziala, awaria przy zamykaniu"
    elif "playing (step 0)" in tekst:
        wynik = "AWARIA w trakcie gry"
    else:
        wynik = "NIE WCZYTUJE SIE"
    meta = ""
    if "tpend: no map piece" in tekst:
        meta = "brak (boss?)"
    elif koniec and re.search(r"\] tpend \S", tekst):
        meta = "tak" if re.search(r"KONIEC no claw", tekst) else "NIE"
    return wynik, meta, brak, (linie[-1][:200] if linie else "")


def test(game, exe, plik, logi, fizyka, limit, sterownik):
    skrot = re.sub(r"[^A-Za-z0-9]+", "_", plik)
    skrypt = os.path.join(logi, skrot + ".txt")
    log = os.path.join(logi, skrot + ".log")
    with open(skrypt, "w", encoding="utf-8") as f:
        f.write(scenariusz(plik))
    env = dict(os.environ, RECLAW_AUTOPLAY=skrypt, RECLAW_AUTOPLAY_LOG=log, RECLAW_FAST="2",
               RECLAW_NO_SAVES="1", RECLAW_WINDOW="640x480@1", SDL_AUDIODRIVER="dummy")
    if fizyka:
        env["RECLAW_PHYSICS"] = fizyka
    if sterownik:
        env["SDL_VIDEODRIVER"] = sterownik
    if os.path.exists(log):
        os.remove(log)
    try:
        kod = subprocess.run([exe], cwd=game, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL, timeout=limit).returncode
    except subprocess.TimeoutExpired:
        kod = "czas"
    tekst = ""
    if os.path.exists(log):
        with open(log, encoding="utf-8", errors="replace") as f:
            tekst = f.read()
    wynik = ocen(tekst, kod)
    os.remove(skrypt)
    if wynik[0] == "dziala" and wynik[1] != "NIE" and not wynik[2] and os.path.exists(log):
        os.remove(log)
    return (plik,) + wynik


def main():
    ap = argparse.ArgumentParser(description="Test wlasnych poziomow w ReClaw")
    ap.add_argument("nazwy", nargs="*", help="tylko poziomy z tym fragmentem w nazwie")
    ap.add_argument("--build", default="experimental", help="builds\\reclaw-windows-<build>")
    ap.add_argument("--gra", default="", help="folder z ReClaw (zamiast --build)")
    ap.add_argument("--fizyka", default="", help="box2d albo tiles5 (domyslnie z config.xml)")
    ap.add_argument("--ile", type=int, default=max(1, min(4, (os.cpu_count() or 2) // 2)), help="ile gier naraz")
    ap.add_argument("--limit", type=int, default=150, help="sekundy na poziom")
    ap.add_argument("--od-nowa", action="store_true", help="takze poziomy juz sprawdzone")
    a = ap.parse_args()

    game = os.path.abspath(a.gra or os.path.join(FOLDER, "builds", "reclaw-windows-" + a.build))
    exe = next((os.path.join(game, n) for n in ("ReClaw.exe", "openclaw.exe", "openclaw")
                if os.path.isfile(os.path.join(game, n))), None)
    if not exe:
        sys.exit("Nie ma ReClaw w %s - najpierw uruchom main-%s.bat." % (game, a.build))
    pliki = {}
    for folder in znajdz_custom(game):
        for n in os.listdir(folder):
            if n.lower().endswith(".wwd"):
                pliki.setdefault(n.lower(), n)
    poziomy = [pliki[k] for k in sorted(pliki)]
    if a.nazwy:
        poziomy = [p for p in poziomy if any(n.lower() in p.lower() for n in a.nazwy)]
    if not poziomy:
        sys.exit("Brak poziomow .WWD w folderze Custom (%s)." % game)

    logi = os.path.join(FOLDER, "logs", "custom-levels" + ("-" + a.fizyka if a.fizyka else ""))
    os.makedirs(logi, exist_ok=True)
    plik_csv = os.path.join(logi, "wyniki.csv")
    wyniki = {}
    if os.path.exists(plik_csv):
        with open(plik_csv, encoding="utf-8-sig", newline="") as f:
            for w in list(csv.reader(f, delimiter=";"))[1:]:
                if len(w) == len(POLA):
                    wyniki[w[0]] = tuple(w)
    do_testu = [p for p in poziomy if a.od_nowa or a.nazwy or p not in wyniki]

    def zapisz():
        with open(plik_csv, "w", encoding="utf-8-sig", newline="") as f:
            w = csv.writer(f, delimiter=";")
            w.writerow(POLA)
            w.writerows(wyniki[k] for k in sorted(wyniki, key=str.lower))

    print("ReClaw:   %s\nPoziomy:  %d, do sprawdzenia %d (po %d naraz)\nWyniki:   %s\n" %
          (exe, len(poziomy), len(do_testu), a.ile, plik_csv))
    if do_testu:
        # bez okien, jesli sie da; inaczej male okna 640x480
        sterownik = "dummy"
        pierwszy = test(game, exe, do_testu[0], logi, a.fizyka, a.limit, sterownik)
        if pierwszy[1] in ("test nie ruszyl", "NIE WCZYTUJE SIE"):
            sterownik = ""
            pierwszy = test(game, exe, do_testu[0], logi, a.fizyka, a.limit, sterownik)
        if pierwszy[1] == "test nie ruszyl":
            sys.exit("ReClaw nie wykonal testu - ten build jest za stary (potrzebny z 23.12 lub nowszy).")
        gotowe = 1
        wyniki[pierwszy[0]] = pierwszy
        print("%4d/%d  %-28s %s" % (gotowe, len(do_testu), pierwszy[1], pierwszy[0]), flush=True)
        with concurrent.futures.ThreadPoolExecutor(a.ile) as pula:
            zadania = [pula.submit(test, game, exe, p, logi, a.fizyka, a.limit, sterownik) for p in do_testu[1:]]
            try:
                for z in concurrent.futures.as_completed(zadania):
                    w = z.result()
                    gotowe += 1
                    wyniki[w[0]] = w
                    zapisz()
                    print("%4d/%d  %-28s %s%s" % (gotowe, len(do_testu), w[1], w[0],
                                                  "  (META NIE DZIALA)" if w[2] == "NIE" else ""), flush=True)
            except KeyboardInterrupt:
                for z in zadania:
                    z.cancel()
                print("\nPrzerwane - uruchom ponownie, zeby dokonczyc.")
        zapisz()

    stan = {}
    for p in poziomy:
        if p in wyniki:
            stan[wyniki[p][1]] = stan.get(wyniki[p][1], 0) + 1
    print("\nRazem:")
    for k in sorted(stan, key=lambda k: -stan[k]):
        print("  %4d  %s" % (stan[k], k))
    print("  %4d  meta nie dziala" % sum(1 for p in poziomy if p in wyniki and wyniki[p][2] == "NIE"))
    print("\nSzczegoly: %s" % plik_csv)


if __name__ == "__main__":
    main()
