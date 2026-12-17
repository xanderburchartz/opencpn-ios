#!/usr/bin/env python3
"""Herstelt de namen van CM93-cellen die bij een download als tekst zijn opgeslagen.

Gezien in ~/Downloads/CM93v2012 (29 nov 2026): per cel van schaal C een leeg bestand "X.C.txt"
(0 bytes) en de gegevens in "X.C (1).txt". Dit script maakt daar weer "X.C" van.

Standaard is het een droogloop: het toont alleen wat het zou doen. Pas met --uitvoeren past het
iets aan. Per cel:
  - "X.C (1).txt" wordt hernoemd naar "X.C", alleen als "X.C" nog niet bestaat;
  - "X.C.txt" wordt verwijderd, alleen als het precies 0 bytes is en de "(1)"-tegenhanger bestaat.
Alles wat daar niet aan voldoet, wordt overgeslagen en gemeld.

Gebruik:
  scripts/herstel-cm93-namen.py [map]               droogloop (standaard ~/Downloads/CM93v2012)
  scripts/herstel-cm93-namen.py [map] --uitvoeren   echt hernoemen en verwijderen
"""
import os
import re
import sys

PATROON = re.compile(r"^(?P<cel>.+\.[A-Z]) \(1\)\.txt$")


def main(argv):
    uitvoeren = "--uitvoeren" in argv
    args = [a for a in argv if a != "--uitvoeren"]
    map_ = os.path.expanduser(args[0] if args else "~/Downloads/CM93v2012")
    if not os.path.isdir(map_):
        print(f"map bestaat niet: {map_}")
        return 1

    hernoem, verwijder, overslaan = [], [], []
    for wortel, _, bestanden in os.walk(map_):
        for naam in sorted(bestanden):
            m = PATROON.match(naam)
            if not m:
                continue
            cel = m.group("cel")
            bron = os.path.join(wortel, naam)
            doel = os.path.join(wortel, cel)
            leeg = os.path.join(wortel, cel + ".txt")
            if os.path.exists(doel):
                overslaan.append(f"{bron}: {cel} bestaat al")
                continue
            if os.path.getsize(bron) == 0:
                overslaan.append(f"{bron}: is zelf leeg")
                continue
            hernoem.append((bron, doel))
            if os.path.exists(leeg):
                if os.path.getsize(leeg) == 0:
                    verwijder.append(leeg)
                else:
                    overslaan.append(f"{leeg}: niet leeg ({os.path.getsize(leeg)} bytes), blijft staan")

    rel = lambda p: os.path.relpath(p, map_)
    print(f"Map: {map_}")
    print(f"{'UITVOEREN' if uitvoeren else 'DROOGLOOP (er verandert niets)'}")
    print(f"Hernoemen: {len(hernoem)}   Verwijderen (lege .txt): {len(verwijder)}   Overgeslagen: {len(overslaan)}")
    for bron, doel in hernoem[:5]:
        print(f"  hernoem  {rel(bron)}  ->  {rel(doel)}")
    if len(hernoem) > 5:
        print(f"  ... en nog {len(hernoem) - 5}")
    for p in verwijder[:5]:
        print(f"  verwijder {rel(p)}  (0 bytes)")
    if len(verwijder) > 5:
        print(f"  ... en nog {len(verwijder) - 5}")
    for s in overslaan:
        print(f"  overgeslagen: {s}")

    if not uitvoeren:
        print("Niets aangepast. Draai met --uitvoeren om dit te doen.")
        return 0

    for bron, doel in hernoem:
        os.rename(bron, doel)
    for p in verwijder:
        if os.path.getsize(p) == 0:
            os.remove(p)
    print("Klaar.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
