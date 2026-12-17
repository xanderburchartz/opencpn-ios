#!/usr/bin/env python3
"""NMEA-scenario OCI-228/OCI-227: CPA met ROT. NMEA 0183 over TCP, 1 Hz, open water (52N 3E).

Gebruik: oci228-scenario.py <poort> <bestand> [--eigenrot | --eigenkompas] [--grens 0.5] [--controle]

Eigen schip: 5 kn noord, RMC + HDT. Met --eigenrot draait het 10 graden per minuut en stuurt het
TIROT (dan alleen de gebogen lijn plus de HDG-lijn, OCI-227); met --eigenkompas draait het net zo,
maar zonder ROT-zin (de plugin leidt de draai af uit het kompas: beide lijnen blijven).
Doelen (AIS type 1, elke 2 s), elk draait tot 90 graden en vaart dan rechtdoor, zoals het model:
  244000001 NAAR    draait naar de eigen koers toe; recht gerekend ruim langs, gebogen dichtbij
  244000002 WEG     recht gerekend kruisend, draait weg
  244000003 GEEN    ROTAIS -128, rechte lijn en rechte CPA
  244000004 SPRINGT meldt koers 030 en 9 kn, met een ROT die per bericht wisselt tussen 4 en 12
                   gr/min: recht gerekend 0,40 en 0,75 NM, dus om de grens; gemiddeld 0,46 NM.
                   Zijn plaats blijft vast ten opzichte van het eigen schip, zodat de situatie
                   minutenlang gelijk blijft.
--grens: de CPA-alarmgrens van de app in NM (voor de keuze van SPRINGT en de controle).
--controle: niets zenden, alleen de CPA's bij de start uitrekenen (recht en gebogen).
Alles wat gezonden wordt, gaat ook naar <bestand>.
"""
import datetime, math, socket, sys, threading, time

args = sys.argv[1:]
CHECK = "--controle" in args
OWNROT = "--eigenrot" in args
OWNCOMPASS = "--eigenkompas" in args
LIMIT = float(args[args.index("--grens") + 1]) if "--grens" in args else 0.5
# OCI-229: --eigenkoers <gr> beginkoers; --stuurkoers <gr> het eigen schip draait (met --eigenrot)
# de korte kant naar die koers en stopt daar, zoals in AUTO; --stuurwissel <gr> --na <s> daarna
# een nieuwe stuurkoers. De doelkoers zelf komt van scripts/oci229-n2k.py.
VALUED = ("--grens", "--eigenkoers", "--stuurkoers", "--stuurwissel", "--na")


def opt(name, default=None):
    return float(args[args.index(name) + 1]) if name in args else default


pos = [a for i, a in enumerate(args) if not a.startswith("--") and not (i > 0 and args[i - 1] in VALUED)]
PORT = int(pos[0]) if pos else 10130
OUT = pos[1] if len(pos) > 1 else "/dev/null"

LAT0, LON0 = 52.0, 3.0
OWN_SOG, OWN_COG, OWN_ROT = 5.0, opt("--eigenkoers", 0.0), (10.0 if OWNROT or OWNCOMPASS else 0.0)
STEER, STEER2, STEER_AFTER = opt("--stuurkoers"), opt("--stuurwissel"), opt("--na", 60.0)


def shortest(a, b):
    d = (b - a) % 360
    return d - 360 if d > 180 else d
KX = 60 * math.cos(math.radians(LAT0))


class Ship:
    def __init__(self, mmsi, name, east, north, cog, sog, rot, limit=90.0, rotais=None, jump=0.0,
                 follow=False):
        self.mmsi, self.name, self.follow = mmsi, name, follow
        self.e, self.n, self.cog, self.sog, self.rot = east, north, cog, sog, rot
        self.limit, self.turned, self.rotais, self.jump = limit, 0.0, rotais, jump
        self.flip = 1

    def step(self, dt_min):
        if self.follow:
            # Stays where it is as seen from the own ship (which goes north).
            self.n += own.sog * dt_min / 60
            return
        r = self.rot if self.turned < self.limit else 0.0
        d = r * dt_min
        if self.turned + abs(d) > self.limit:
            d = math.copysign(self.limit - self.turned, d)
        c = self.cog + d / 2
        dist = self.sog * dt_min / 60
        self.e += dist * math.sin(math.radians(c))
        self.n += dist * math.cos(math.radians(c))
        self.cog = (self.cog + d) % 360
        self.turned += abs(d)

    def ll(self):
        return LAT0 + self.n / 60, LON0 + self.e / KX

    def ais_rot(self):
        if self.rotais is not None:
            return self.rotais
        r = self.rot if self.turned < self.limit else 0.0
        if self.jump:
            self.flip = -self.flip
            r = r + self.flip * self.jump
        return int(round(math.copysign(4.733 * math.sqrt(abs(r)), r))) if r else 0


def closest(t, o, horizon=30.0, step=10 / 60):
    """Zelfde model als app/ios/cpa_turn_calc.h: draaien tot de grens, dan rechtdoor."""
    def adv(m, t0, dt):
        lim = m[5] / abs(m[4]) if m[4] else math.inf
        c = m[2] + m[4] * min(t0 + dt / 2, lim)
        d = m[3] * dt / 60
        return [m[0] + d * math.sin(math.radians(c)), m[1] + d * math.cos(math.radians(c))] + m[2:]
    best = (math.hypot(t[0] - o[0], t[1] - o[1]), 0.0)
    t0, o0, i = list(t), list(o), 0
    while i * step < horizon:
        t1, o1 = adv(t0, i * step, step), adv(o0, i * step, step)
        ax, ay = t0[0] - o0[0], t0[1] - o0[1]
        vx, vy = (t1[0] - o1[0]) - ax, (t1[1] - o1[1]) - ay
        vv = vx * vx + vy * vy
        f = min(1, max(0, -(ax * vx + ay * vy) / vv)) if vv > 1e-18 else 0
        dist = math.hypot(ax + f * vx, ay + f * vy)
        if dist < best[0]:
            best = (dist, (i + f) * step)
        t0, o0, i = t1, o1, i + 1
    return best


def ais_turn(r):
    if r is None or r < -126 or r > 126:
        return 0.0
    v = r / 4.733
    return -v * v if r < 0 else v * v


own = Ship(0, "EIGEN", 0, 0, OWN_COG, OWN_SOG, OWN_ROT)


def steer_to(course):
    """Het eigen schip draait de korte kant naar `course` en stopt daar."""
    d = shortest(own.cog, course)
    own.rot, own.limit, own.turned = math.copysign(OWN_ROT, d), abs(d), 0.0


if STEER is not None:
    steer_to(STEER)
targets = [
    Ship(244000001, "NAAR", -1.5, 1.5, 45, 10, 15),
    Ship(244000002, "WEG", 3.0, 3.5, 240, 10, 15),
    Ship(244000003, "GEEN", 2.6, -0.6, 300, 9, 0, rotais=-128),
    Ship(244000004, "SPRINGT", -2.5, 1.0, 30, 9, 8, jump=4, follow=True),
]
if STEER is not None and "--opkoers" in args:
    # OCI-229: a slow ship 1.5 NM ahead on the heading to steer, past the end of the turn.
    a = Ship(0, "", 0, 0, own.cog, own.sog, own.rot, own.limit)
    for _ in range(int(own.limit / OWN_ROT * 60) + 1):
        a.step(1 / 60)
    r = math.radians(STEER)
    targets.append(Ship(244000005, "OPKOERS", a.e + 1.5 * math.sin(r), a.n + 1.5 * math.cos(r), STEER, 0.5, 0))


def report():
    o = [own.e, own.n, own.cog, own.sog, own.rot, own.limit]
    print(f"CPA-grens {LIMIT} NM; eigen schip {OWN_SOG} kn, draai {OWN_ROT} gr/min")
    for t in targets:
        straight = closest([t.e, t.n, t.cog, t.sog, 0, 90], o[:4] + [0, 90])
        rot = ais_turn(t.rotais) if t.rotais is not None else t.rot
        curved = closest([t.e, t.n, t.cog, t.sog, rot, t.limit], o)
        print(f"{t.name:8s} recht CPA {straight[0]:.2f} NM na {straight[1]:.1f} min; "
              f"gebogen CPA {curved[0]:.2f} NM na {curved[1]:.1f} min")
        if STEER is not None:
            free = closest([t.e, t.n, t.cog, t.sog, rot, t.limit], o[:5] + [90])
            print(f"         zonder doelkoers (draaigrens 90): CPA {free[0]:.2f} NM na {free[1]:.1f} min")
        if t.jump:
            for r in (t.rot - t.jump, t.rot + t.jump):
                c = closest([t.e, t.n, t.cog, t.sog, r, t.limit], o)
                print(f"         met {r:+.0f} gr/min: CPA {c[0]:.2f} NM")


if CHECK:
    report()
    sys.exit(0)


def cs(b):
    c = 0
    for ch in b:
        c ^= ord(ch)
    return f"{c:02X}"


def s(b):
    return f"${b}*{cs(b)}\r\n"


def fmt(lat, lon):
    la, lo = abs(lat), abs(lon)
    return (f"{int(la):02d}{(la-int(la))*60:07.4f},{'N' if lat>=0 else 'S'}",
            f"{int(lo):03d}{(lo-int(lo))*60:07.4f},{'E' if lon>=0 else 'W'}")


def sixbit(bits):
    out = ""
    for i in range(0, len(bits), 6):
        v = int(bits[i:i+6].ljust(6, "0"), 2)
        out += chr(v + 48 if v < 40 else v + 56)
    return out, (6 - len(bits) % 6) % 6


def ais1(t):
    def u(v, n):
        return format(v & ((1 << n) - 1), f"0{n}b")
    lat, lon = t.ll()
    b = (u(1, 6) + u(0, 2) + u(t.mmsi, 30) + u(0, 4) + u(t.ais_rot(), 8) + u(int(t.sog*10), 10) + u(0, 1)
         + u(int(round(lon*600000)), 28) + u(int(round(lat*600000)), 27) + u(int(t.cog*10), 12)
         + u(int(t.cog) % 360, 9) + u(datetime.datetime.utcnow().second, 6) + u(0, 2) + u(0, 3) + u(0, 1) + u(0, 19))
    p, fill = sixbit(b)
    return s(f"AIVDM,1,1,,A,{p},{fill}")


def ais5(t):
    def u(v, n):
        return format(v & ((1 << n) - 1), f"0{n}b")
    def txt(x, n):
        tab = "@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_ !\"#$%&'()*+,-./0123456789:;<=>?"
        x = x.upper().ljust(n)[:n]
        return "".join(u(tab.index(ch) if ch in tab else 0, 6) for ch in x)
    b = (u(5, 6) + u(0, 2) + u(t.mmsi, 30) + u(0, 2) + u(0, 30) + txt("", 7) + txt(t.name, 20) + u(70, 8)
         + u(50, 9) + u(50, 9) + u(5, 6) + u(5, 6) + u(1, 4) + u(0, 4) + u(0, 5) + u(0, 5) + u(0, 6)
         + u(50, 8) + txt("", 20) + u(0, 1) + u(0, 1))
    p, fill = sixbit(b)
    half = len(p) // 2
    return [s(f"AIVDM,2,1,1,A,{p[:half]},0"), s(f"AIVDM,2,2,1,A,{p[half:]},{fill}")]


clients, lock = [], threading.Lock()
log = open(OUT, "w")


def serve():
    srv = socket.socket()
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("0.0.0.0", PORT))
    srv.listen(4)
    while True:
        c, _ = srv.accept()
        with lock:
            clients.append(c)


threading.Thread(target=serve, daemon=True).start()
report()
tick = 0
while True:
    now = datetime.datetime.utcnow()
    lat, lon = own.ll()
    la, lo = fmt(lat, lon)
    msgs = [s(f"GPRMC,{now:%H%M%S}.00,A,{la},{lo},{own.sog:.1f},{own.cog:.1f},{now:%d%m%y},,,A"),
            s(f"HCHDT,{own.cog:.1f},T")]
    if OWNROT:
        msgs.append(s(f"TIROT,{own.rot if own.turned < own.limit else 0:.1f},A"))
    if tick % 2 == 0:
        msgs += [ais1(t) for t in targets]
    if tick % 30 == 0:
        for t in targets:
            msgs += ais5(t)
    data = "".join(msgs)
    log.write(data)
    log.flush()
    with lock:
        for c in clients[:]:
            try:
                c.sendall(data.encode())
            except OSError:
                clients.remove(c)
    if STEER2 is not None and tick == int(STEER_AFTER):
        steer_to(STEER2)
    own.step(1 / 60)
    for t in targets:
        t.step(1 / 60)
    tick += 1
    time.sleep(1)
