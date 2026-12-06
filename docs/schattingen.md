# Schattingen en werkelijke tijd

Doel: betere schattingen. Lees dit vóór je een tijdsinschatting geeft en corrigeer je eerste gevoel met de
verhouding hieronder. Vul na elke oplevering de werkelijke tijd in. Werkelijke tijd = eigen werktijd van de sessie,
afgeleid uit berichten en commit-tijden; wachten op Xander, Apple, builds van anderen of een vastgelopen Mac telt
niet mee (zet dat apart in de kolom Opmerking).

Afspraak Xander, 28 nov 2026: "doe dat maar" (op het voorstel om schatting en uitkomst bij te houden).

## Vuistregel tot nu toe

Schattingen van sessies én van de regie waren steeds 5 tot 20 keer te ruim. Afgebakend UI-werk met bestaande
helpers (iOS-laag, Watchdog/Polar-aanpak) kost uren, geen dagen. Schat in uren en noem het grootste risico.

## Register

| Datum | Klus | Wie schatte | Schatting | Werkelijk | Verhouding | Opmerking |
|---|---|---|---|---|---|---|
| 8 nov 2026 | Port OpenCPN naar iOS tot draaiende app met plugins | regie | weken tot maanden | 4 à 5 dagen | ~10x te ruim | met parallelle sessies |
| 28 nov 2026 | Watchdog Alarmacties iPad: oorzaak + omweg | layout | ongeveer 1 uur (plus 30 min zoeken) | ~40 min (commit 408232d 14:17) | ~2x te ruim | |
| 28 nov 2026 | Opmaak Weerroutering + Climatology in iOS 26-stijl (voorkeuren, WR-tabel iPad, GRIB Wereld iPhone) | layout: 2,5 à 3 dagen, opnieuw: 2 uur (start 21:10); regie: 1 à 1,5 dag; Xander: hooguit 2 uur | | ~1 u 50 min eigen werk (21:10–23:15, min ~15 min crash en herstart) | 2 uur ~goed; dagen ~10x te ruim | daarnaast opgelost: laadvensters 's nachts licht, kopbalktitel bij grote tekst, nachtfilter dubbel in bladen |
| 28 nov 2026 | Rest van build 13 na samenvoegen (glas bladknoppen, iPad-zijbalk, voorkeursvensters WR/Climatology/Dashboard, kleine punten) | regie | 3 à 5 dagen werk | *nog in te vullen* | | |
| 28 nov 2026 | Dashboard + Tactics voorkeuren in iOS-stijl | layout | 1,5 à 2 dagen | – | | overgenomen door de getijsessie (zie onder) |
| 28 nov 2026 | iPad-Instellingen als split view met zijbalk | layout | 3 à 4 dagen; opnieuw: 3 uur | *nog in te vullen* | | risico: de bladhoogte-logica (ocpnios_want_h) en terug-navigatie |
| 28 nov 2026 | Overige pluginvoorkeuren iOS-stijl (build 14) | layout | ~2 dagen | *nog in te vullen* | | |
| 28 nov 2026 | Weerroutering #2 (GRIB), #3 (positie uit routepunt), #4 (climatology_pi met data), release en master, iPhone en iPad | getijsessie; regie impliciet | sessie: geen; regie: "te groot voor de snelle build 12", dus build 12 intern gehouden | ~1 u 15 min (19:30–20:35, plus master-tests tot 20:33) | regie fors te ruim | had in build 12 gekund |
| 28 nov 2026 | A9 plugininstellingen bij naar de achtergrond (6 plugins, haak, tests) | getijsessie; regie impliciet | sessie: geen; regie: "later" in trajecten.md (als grote klus gezien) | ~25 min (20:37–20:50 bouwen en testen, plus commits) | regie fors te ruim | bouwtijden (~1 min per incrementele build) inbegrepen |
| 28 nov 2026 | Dashboard + Tactics voorkeuren in iOS 26-stijl (overgenomen van layout) | getijsessie | 3 u (beide; Tactics deelt de dialoog met Dashboard) | *nog in te vullen* | | grootste risico: de wx-dialoog met notebook en lijst ter plekke ombouwen tot navigatie; Tactics wijkt af |
| 28 nov 2026 | Glas onder de kopknoppen van bladen (native iOS 26-glasknop) | layout | geen schatting vooraf | ~45 min (eerste poging 20:20–20:35, native knop 20:40–20:56) | | |
| 28 nov 2026 | Kaarten downloaden iPad: 80 pt te ver schuifbaar | layout | 45 min | *nog in te vullen* | | eerdere zoektocht ~30 min zonder oorzaak |
| 28 nov 2026 | Schakelaar "Scherm aan houden" (Instellingen › Scherm, conf, zoeken, test iPhone/iPad) | layout | 45 min | *nog in te vullen* | | test met Automatisch slot 30 s in de sim |
| 28 nov 2026 | Werkbalk blijft na automatisch verbergen staan en reageert niet (release, iPhone) | layout | 45 min | *nog in te vullen* | | eerst nabootsen |
| 29 nov 2026 | Kompas/satellietblok flitst bij terug uit Instellingen (Pro Max) | layout | 1 u | ~35 min | | eerst nabootsen op Pro Max-formaat |
| 29 nov 2026 | Alle Instellingen-pagina's licht/donker/nacht: rijhoogte 44, insets, witte kaders | layout | 2 u | *nog in te vullen* | | tien onderwerpen, Pro Max |
| 29 nov 2026 | Climatology Config: tabbladen naar segmentkeuze | layout | 45 min | *nog in te vullen* | | |
| 29 nov 2026 | Herkenning op vertaalde naam/titel in app/ios vervangen, test es/de | layout | 1 u | *nog in te vullen* | | |
| 29 nov 2026 | Vertaalbaarheid iOS-laag (catalogus nl/es/fr/de/sv/it, taalmenu, losse Engelse teksten) | layout | 3 u | *nog in te vullen* | | eerder 2 u, nu met taalmenu en testverslagteksten |
| 29 nov 2026 | Testverslag build 13 (landkleur/satelliet nacht, variatieveld, Eenheden draaien, afgekapte titels, kleine punten) | layout | 3 u | *nog in te vullen* | | landkleur mogelijk kern (OpenCPN-sessie) |
| 29 nov 2026 | Testhaak: meerdere schermen per start (seintje, closed/done), menu-log en laadvenster | layout | 1,5 u | ~1 u 45 min | ~40 min (slots, load) | vijf crashes/hangers in de haak zelf gevonden en opgelost |
| 29 nov 2026 | Kleine pluginvensters: iPad popover aan de werkbalkknop, iPhone blad met eigen hoogte, radarinhoud als inset grouped list | layout | 5 u | ~1 u 10 min eigen werk voor de laag (12:29-13:00 plus testen), radarinhoud apart bij de OpenCPN-sessie | ~4x te ruim | daarnaast opgelost: iPad-bladen met een brede minimummaat liepen buiten beeld (Navico-instellingen) |
| 29 nov 2026 | Build 13 layout blok 1: toetsenbord bij contextmenu en ⋯-menu Routebeheer (veld vinden, menu geeft nooit focus aan tekstveld, sim iPhone/iPad) | layoutsessie 3 | 45 min | ~25 min (13:05-13:16 plus iPad-test 13:35) | 0,6 | |
| 29 nov 2026 | Build 13 layout blok 2: reviewpunten popovers 3176635 (1 blokkerend, 3 belangrijk, kleine waar goedkoop; draaien, multitasking, vegen, ShowModal, re-show testen) | layoutsessie 3 | 2 u | ~35 min (13:16-13:42) | 0,3 | draaien en smal venster gaven drie extra fouten (knoppen werkbalk na draaien, hoogtegroei, greep) |
| 29 nov 2026 | Build 13 layout blok 3: visuele review B1/P1, B2 (toetsenbord, legenda, iconen), I1, I2, I5/I6/I8, Dynamic Type begrenzen | layoutsessie 3 | 5 u | ~70 min (13:43-14:50) | 0,25 | wachten op bouw (~30 s per keer) inbegrepen; iOS-menu's volgen de tekstbegrenzing niet (systeem) |
| 29 nov 2026 | Build 13 layout blok 4: radarinhoud in de popover testen met de OpenCPN-sessie | layoutsessie 3 | 30 min | ~10 min (samen met review 2, anker) | 0,3 | hangt af van radar_pi-stand OpenCPN-sessie |
| 29 nov 2026 | Build 13 layout (a): radarbeeld (PPI) blijft boven bedieningsvenster na keuze radartype (iPad) | layoutsessie 3 | 30 min | ~20 min | 0,7 | radar nodig in de simulator (afstemmen OpenCPN-sessie) |
| 29 nov 2026 | Build 13 layout (b): Verbindingen na licht-donker-licht wit op wit, velden zwart | layoutsessie 3 | 30 min | ~12 min | 0,4 | raakt connections_ios/fit_width, afstemmen met wt-b13o |
| 29 nov 2026 | Build 13 layout: contextmenu tijdens lange druk (niet pas na loslaten), iPhone en iPad | layoutsessie 3 | 30 min | ~60 min | 2,0 | tik-gereedschap van de simulator laat een aanraking open; testen kostte de meeste tijd |
| 29 nov 2026 | Build 13 layout punt 5 (b): aangetikt paneel boven een blad, PPI eronder; Verbindingen in schemer en nacht | layoutsessie 3 | geen vooraf (meteen na de review gestart) | ~50 min | | eigen rekenfout in tikcoördinaten kostte ~15 min |
| 29 nov 2026 | Build 13 layout: review van de lange druk, punt 6 en 7 (lange druk alleen op de kaart, LEFT_UP, venster van de druk, nieuwe opmaak tekstgrootte, commentaar) | layoutsessie 3 | geen vooraf (meteen na de review gestart) | ~45 min | | routepunt- en markeringsproeven op iPhone, radarproef op iPad |
| 29 nov 2026 | Build 13 layout: Uitgebreid-tabblad Markeringspunt/Route/Track-eigenschappen te breed op smalle iPhones | layoutsessie 3 | 60 min | ~80 min | 1,3 | QGroupBox in wxQt meet zijn kinderen mee; late herindeling na FitSheetContent; testhaak eigenschappen/ erbij |
| 29 nov 2026 | Build 13 layout: Track-eigenschappen zwart vlak; Routebeheer dubbele tab Routes | layoutsessie 3 | 40 min | ~30 min | 0,75 | oorzaak zwart: stylesheet-selector van het bladscrollvlak gold voor elk QScrollArea |
| 29 nov 2026 | Build 13 layout: review 7265d2f (terugzetten FitWideGrids, typebeperking, timer, kleine punten) | layoutsessie 3 | 60 min | ~55 min | 0,9 | breder iPad-venster (Stage Manager) niet te sturen in de simulator; draaien als vervanger |
| 29 nov 2026 | 13.1: Over-venster na kleurwissel zwarte vlakken achter links, links afgekapt (iPad) | layoutsessie 3 | 60 min | ~45 min | 0,75 | twee oorzaken: wx-achtergrondkleur van links en SetMinWidth bij herindeling |
| 30 nov 2026 | 13.1 A+B: Over op build13.1 met iPhone-test; contrast donker (statusvak, glas) en nacht (Dashboard/Tactics, schaalbalk, links en grijze regels in bladen) | layoutsessie 3 | 2 u | ~30 min (08:25–08:55, zonder review en kernhaak) | 0,25 | onderweg gevonden: Over-versieregel in donker en links in nacht te zwak, meegenomen |
| 30 nov 2026 | 13.1 C: onderzoek wegklappen per balk, schatting | layoutsessie 3 | 30 min | ~10 min | 0,3 | |
| 30 nov 2026 | 13.1 review A+B: B2-B9 oplossen en testlijst 1-7 | layoutsessie 3 | geen vooraf (direct na review) | ~35 min (09:05–09:25 plus tests) | | twee oude fouten gevonden (HTML-tekst en Watchdog-knop na wissel), aan de regie voorgelegd |
| 30 nov 2026 | 13.1 C: wegklappen alleen naar de zijkant, alles weg bij nieuwe installatie | layoutsessie 3 | 1 u 45 min | ~30 min (09:25–09:35 bouwen en testen, plus grepen-uitwijken) | 0,3 | onderweg: greep van het statusvak over het kompasvak, meegenomen |
| 5 dec 2026 | Build 13.2 nachtkleuren (6 punten: gshhs, HTML-tekst, kompasroos R2, glas R3, Tactics-kaartlijnen, blad bij wissel, GRIB-balk), sim dag/schemer/nacht voor en na | opencpn-sessie 2 | 2 u eigen werk (gecorrigeerd met ~0,5), bouw en slot apart | ~55 min (07:50–08:45, met desktopbouw en commits; wachten op slot apart) | 0,45 | risico: HTML-tekstkleur zit in wx (gedeelde wxqt-install), blad-bij-wissel in de filtervolgorde |
| 5 dec 2026 | Overig a-e plus review build13.2-nacht (nachtfilter, masterpatch, kleine punten) | opencpn-sessie 2 | geen vooraf (opdracht doorlopend, regie: zonder wachten) | ~1 u 20 min eigen werk (08:45–09:45 plus vergelijking), wachten op slot ~25 min apart | | a niet nagebootst (vraag uit), e onderweg gevonden oorzaak statusbalk |
| 5 dec 2026 | CM93-dekking uit de aanwezige blokmappen (quilt.cpp), kern release en master, desktop- en iOS-build, sim voor/na met dezelfde set en zoomniveaus | opencpn-sessie 2 | 3 u ruw, gecorrigeerd met ~0,4: 1 u 15 min eigen werk; wachten op slot apart | ca. 1 u 30 min eigen werk (bouwen en sim-wachttijd apart) | 1,2 | risico: Z-cellen (40 graden) steken buiten hun blokmap; lengte over 180 graden |
| 5 dec 2026 | CM93 tekent ook als het beeldmidden in een gat van de set ligt (cm93.cpp PrepareChartScale), release en master, builds, sim voor/na gaten plus Europa en Wadden | opencpn-sessie 2 | 2 u ruw, gecorrigeerd met ~0,5: 1 u eigen werk; wachten op slot apart | ca. 50 min eigen werk (bouwen en wachten op CPU apart) | 0,8 | risico: extra bestandsscans per beeldwissel in lege gebieden |
| 5 dec 2026 | CM93 reviewpunten 1-4 (cm93.cpp, quilt.cpp), release en master, builds, sim: prestatie voor/na, antimeridiaan, Kaarten bijwerken, vier vaste beelden | opencpn-sessie 2 | geen schatting vooraf gegeven (vergeten); achteraf zou 1 u gecorrigeerd passen | ca. 1 u 10 min eigen werk (bouwen en wachten op CPU apart) | | les: ook bij een reviewronde eerst schatten |
| 5 dec 2026 | gshhs 0057: grijze wereldkaart bij start in schemer/nacht (S52 nog niet geladen), release en master, desktop en sim | opencpn-sessie 2 | 1 u 30 min ruw, gecorrigeerd ~0,45: 40 min eigen werk | ~30 min eigen werk (11:13-11:42, bouwen en opnames apart) | 0,75 | voorrang boven cm93-upstream |
| 5 dec 2026 | Crashrapport na herstart (13.2): broodkruimels, MetricKit, vlag schoon afgesloten, iOS-sheet met Deel/GitHub/Niet nu, nachtstand, testhaak, sim iPhone en iPad | crashrapportsessie | 3 u eigen werk (code 1,5 u, bouwen en testen 1,5 u) | ~55 min eigen werk (08:20-09:30, min ~15 min wachten op een simulatorslot en de eerste volledige bouw) | ~3x te ruim | grootste risico: MetricKit levert in de simulator niets (alleen de terugval en de eigen signaalstapel te testen); volledige eerste bouw in een nieuwe worktree op een drukke Mac |
| 5 dec 2026 | Build 14: Kaarten downloaden, voortgang na Gereed en catalogus nooit in de configmap (bestaande verplaatsen) | crashrapportsessie | 2 u 30 min (migratie 45 min, bewaking 15 min, voortgang 40 min, meten en testen voor/na in de sim 40 min, logboek 10 min) | ~55 min (09:20-10:15 inclusief lezen) | 0,35 | eerdere schatting 1-1,5 u zonder echte download en meting |
| 6 dec 2026 | Polar laden loopt vast op iPhone (bavaria-csv): nadoen in sim, oorzaak, fix, Tactics-laden vergelijken | opencpn-sessie 2 | 1 u 30 min ruw, gecorrigeerd ~0,5: 45 min eigen werk, bouw apart | ~40 min eigen werk (02:05-02:45, bouwen apart) | 0,9 | toestel niet bereikbaar: /private-pad nagebootst met een symlink |
