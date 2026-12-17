#!/usr/bin/env python3
"""Vergelijkt de koersen in een kompas-*.csv van de meetversie (OCI-154).

Gebruik: scripts/kompas-analyse.py bestand.csv [--tijd]

Alle koersen zijn waar. Verschillen zijn "min de iOS-koers", van -180 tot 180.
iOS    koers van Core Location (op de simulator: de verzonden testkoers)
CM     koers van CoreMotion (met referentie magnetisch: plus de variatie)
sent   laatst verzonden koers
gHdt   koers in OpenCPN
drawn  koers waarmee het scheepje getekend is
Richting: kwadrant van de iOS-koers (noord is 315 tot 45). Draaien: iOS-koers over ongeveer een
seconde, meer dan 5 graden per seconde; stil telt apart, met de laatste draairichting ervoor.
--tijd  schrijft ook elke regel uit.
"""
import csv, math, sys
from statistics import median


def num(r, k):
    try:
        return float(r[k])
    except ValueError:
        return math.nan


def diff(a, b):
    return (a - b + 180) % 360 - 180


def mean_angle(v):
    s = sum(math.sin(math.radians(x)) for x in v)
    c = sum(math.cos(math.radians(x)) for x in v)
    return math.degrees(math.atan2(s, c)) % 360


def load(name):
    rows = []
    for r in csv.DictReader(open(name)):
        if None in r.values():
            continue  # afgebroken laatste regel
        ios = num(r, "cl_true")
        if math.isnan(ios) or ios < 0:  # geen ware koers: magnetisch plus variatie
            ios = num(r, "cl_mag") + (0 if math.isnan(num(r, "gVar")) else num(r, "gVar"))
        if math.isnan(ios):
            ios = num(r, "sent_true")
        cm = num(r, "cm_heading")
        if cm < 0:
            cm = math.nan
        if r["cm_frame"] == "magnetic" and not math.isnan(num(r, "gVar")):
            cm += num(r, "gVar")
        rows.append(dict(t=num(r, "time"), iOS=ios, CM=cm, sent=num(r, "sent_true"), gHdt=num(r, "gHdt"),
                         drawn=num(r, "drawn_true"), acc=num(r, "cl_acc"), raw=r))
    return [r for r in rows if not math.isnan(r["iOS"])]


def turning(rows):
    last, j = "-", 0
    for i, r in enumerate(rows):
        while rows[i]["t"] - rows[j]["t"] > 1.1:
            j += 1
        dt = r["t"] - rows[j]["t"]
        rate = diff(r["iOS"], rows[j]["iOS"]) / dt if dt > 0.5 else 0
        r["rate"] = rate
        if abs(rate) > 5:
            last = "rechtsom" if rate > 0 else "linksom"
            r["turn"] = last
        else:
            r["turn"] = "stil na " + last


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    rows = load(sys.argv[1])
    if not rows:
        sys.exit("geen regels met een koers")
    turning(rows)
    raw = [r["raw"] for r in rows]
    print(f"{len(rows)} regels, {rows[-1]['t'] - rows[0]['t']:.0f} s")
    for k in ("state", "cm_frame", "cl_orient", "screen", "device", "up_mode", "source", "ten_hz", "cm_mag_cal"):
        n = {}
        for r in raw:
            n[r[k]] = n.get(r[k], 0) + 1
        print(f"  {k}: " + ", ".join(f"{a or 'leeg'} {b}x" for a, b in n.items()))
    acc = [r["acc"] for r in rows if not math.isnan(r["acc"])]
    if acc:
        print(f"  nauwkeurigheid iOS: {min(acc):.0f} tot {max(acc):.0f} graden, mediaan {median(acc):.0f}")

    cols = ("CM", "sent", "gHdt", "drawn")
    print("\nGemiddelde koers, en daarachter de mediaan en de grootste afwijking van iOS")
    print(f"{'richting':9}{'draaien':18}{'n':>5}{'iOS':>7}" + "".join(f"{c:>21}" for c in cols))
    for q, name in enumerate(("noord", "oost", "zuid", "west")):
        for turn in ("rechtsom", "stil na rechtsom", "linksom", "stil na linksom", "stil na -"):
            s = [r for r in rows if int(((r["iOS"] + 45) % 360) // 90) == q and r["turn"] == turn]
            if not s:
                continue
            line = f"{name:9}{turn:18}{len(s):5}{mean_angle([r['iOS'] for r in s]):7.0f}"
            for c in cols:
                v = [r for r in s if not math.isnan(r[c])]
                if not v:
                    line += f"{'-':>21}"
                    continue
                d = [diff(r[c], r["iOS"]) for r in v]
                line += f"{mean_angle([r[c] for r in v]):7.0f} {median(d):+6.0f} {max(d, key=abs):+6.0f}"
            print(line)

    print("\nDraai per stuk: hoeveel graden draait elke koers mee (drawn loopt ook door tot de volgende draai)")
    print(f"{'van':>6}{'tot s':>7}{'iOS':>8}" + "".join(f"{c:>8}" for c in cols))

    def swept(s, c):
        v = [r[c] for r in s if not math.isnan(r[c])]
        return sum(diff(b, a) for a, b in zip(v, v[1:])) if len(v) > 1 else math.nan

    starts = [i for i, r in enumerate(rows)
              if abs(r["rate"]) > 5 and (i == 0 or rows[i - 1]["turn"] != r["turn"])]
    for a, b in zip(starts, starts[1:] + [len(rows)]):
        s = rows[max(a - 4, 0):max(b - 4, a + 1)]
        if abs(swept(s, "iOS")) < 10:
            continue
        print(f"{s[0]['t'] - rows[0]['t']:6.0f}{s[-1]['t'] - rows[0]['t']:7.0f}{swept(s, 'iOS'):+8.0f}" +
              "".join(f"{swept(s, c):+8.0f}" if not math.isnan(swept(s, c)) else f"{'-':>8}" for c in cols))

    if "--tijd" in sys.argv:
        print("\n     s  " + "".join(f"{c:>8}" for c in ("iOS",) + cols) + "  draaien")
        for r in rows:
            print(f"{r['t'] - rows[0]['t']:6.1f}  " + "".join(f"{r[c]:8.1f}" for c in ("iOS",) + cols) + "  " + r["turn"])


main()
