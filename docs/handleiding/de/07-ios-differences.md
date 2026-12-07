# Unterschiede zur Desktop-Version

Karten, Routen, AIS und Plugins funktionieren wie in OpenCPN auf einem Desktop-Rechner. Das
[OpenCPN-Handbuch](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic)
(auf Englisch) gilt. Diese Seite nennt, was auf einem iPhone oder iPad anders funktioniert.

## Einstellungen statt Optionen

**Optionen** heißt hier **Einstellungen** und ist aufgebaut wie die iOS-App Einstellungen, mit
zehn Themen: Kartenanzeige, Karten und Gezeiten, Bildschirm, Einheiten,
Eigenes Schiff und AIS, Routen und Marken, Verbindungen, Warnungen und Töne,
Plugins und Info und Reparatur. Das Suchfeld oben findet eine Einstellung über ihren
Namen.

Einige Desktop-Einstellungen fehlen, weil sie auf einem Telefon oder Tablet nur einen richtigen
Wert haben. Sie sind immer eingeschaltet: OpenGL, flüssiges Verschieben und Zoomen, die
Touchscreen-Oberfläche. Nord oben oder Kurs oben stellen Sie mit dem Kompassfeld oben rechts
ein.

Eine Zeile, die Sie in den Einstellungen löschen, bleibt durchgestrichen mit **Rückgängig**, bis
Sie auf **Beendet** tippen. **Änderungen zurücksetzen** oben auf der Hauptseite der Einstellungen holt alle gelöschten Zeilen zurück.

## Menüs

Es gibt keine Menüleiste. Halten Sie die Karte gedrückt, um das Kartenmenü zu öffnen
([Gesten](05-gestures.md)). Es zeigt nur Aktionen für die gedrückte Stelle oder das Objekt
dort. Neue Route, Kartengruppen, Zoom und die Overlays sind in der Werkzeugleiste.

Bereiche am unteren Bildschirmrand, etwa GRIB, die AIS-Zielliste und die Autopiloten, haben
oben einen Griff. Ziehen Sie daran, um den Bereich größer oder kleiner zu machen, oder nach
unten, um ihn zu schließen.

## Plugins sind eingebaut

iOS erlaubt einer App nicht, während der Laufzeit Plugins zu laden. Deshalb sind die Plugins
Teil der App. Es gibt keine Plugin-Verwaltung, und Sie können keine weiteren Plugins
hinzufügen. Siehe [Plugins](06-plugins.md).

## Dateien

Karten, GRIB-Dateien, Tracks, VDR-Aufzeichnungen und Protokolle liegen im eigenen Ordner der
App. In der App Dateien ist das **Auf meinem iPhone › OpenCPN** oder
**Auf meinem iPad › OpenCPN**.

Um eine Route, einen Track oder eine Marke an ein anderes Gerät zu senden, öffnen Sie die
Routen- und Markenverwaltung und verwenden **Teilen** unten im Menü **⋯** (scrollen Sie nach unten, wenn Sie es nicht sehen). Dabei entsteht eine
GPX-Datei, und das Teilen-Menü von iOS öffnet sich (AirDrop, Mail, In Dateien sichern).

## Aussehen

- Die Oberfläche folgt dem hellen oder dunklen Erscheinungsbild des Geräts. Die Karte behält
  das Farbschema Tag, Dämmerung oder Nacht, das Sie wählen. Bei Dämmerung und Nacht ist die
  ganze Oberfläche gedämpft rot, auch Sheets, Fenster und die Tasten auf der Karte.
- Der Text folgt der Textgröße, die Sie in der iOS-App Einstellungen eingestellt haben. Die
  Schrifteinstellungen der Desktop-Version fehlen.
- Die Werkzeugleiste und die Felder auf der Karte lassen sich zur Seite einschieben. Tippen
  Sie auf den Reiter am Rand, um sie zurückzuholen ([Gesten](05-gestures.md)).

## Kartenleiste und Umrisse

Unter **Einstellungen › Bildschirm › Kartenleiste** stehen **Zeige die Karten Leiste** und **Erweiterte Informationen**. **Kartenumrisse anzeigen** unter **Einstellungen › Kartenanzeige** schaltet die Umrisse der Karten ein und aus.

## Nicht verfügbar

- Serielle und USB-Verbindungen. Daten kommen über das Netzwerk oder vom GPS des Geräts
  ([Das Boot verbinden](04-connections.md)).
- Verschlüsselte o-charts-Karten. Das Plugin o-charts ist enthalten, der Dienst, der diese
  Karten entschlüsselt, aber nicht.

Zurück zum [Inhalt](README.md)
