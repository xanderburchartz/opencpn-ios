# Das Boot verbinden

Die App empfängt Daten vom Boot über WLAN: von einem NMEA-0183-Multiplexer, einem
NMEA-2000-Gateway oder einem Signal-K-Server. Das iPhone oder iPad muss im Bordnetz sein.

Öffnen Sie **Einstellungen › Verbindungen**. Jede Verbindung zeigt, ob Daten ankommen:
**Empfang**, **Keine Daten** oder **Nicht erreichbar**.

## Quellen suchen

Tippen Sie auf **Quellen suchen**. Die App horcht und sucht im Netzwerk nach:

- NMEA-Daten über UDP auf den Ports 10110, 2000 und 1458;
- NMEA-Daten über TCP auf den Ports 10110, 2000, 1456, 1457 und 39150, auf den Adressen Ihres
  eigenen Netzwerks;
- Signal-K-Servern.

Wählen Sie die gewünschten Quellen aus und bestätigen Sie. Sie werden als Eingangsverbindungen
hinzugefügt, die nur empfangen.

## Eine Verbindung selbst hinzufügen

Tippen Sie auf **Verbindung hinzufügen** und wählen Sie **Netzwerk**. Stellen Sie dann ein:

| Einstellung | Auswahl |
|---|---|
| **Netzwerkprotokoll** | **TCP**, **UDP**, **GPSD** oder **Signal K**, je nachdem, was Ihr Gateway oder Server verwendet |
| **Datenprotokoll** | **NMEA 0183**, oder **NMEA 2000** für ein NMEA-2000-Gateway |
| **Adresse** | die IP-Adresse des Gateways oder Servers |
| **Daten-Port** | der Port des Gateways oder Servers |

Tippen Sie auf **Beendet**. Voreingestellt sind Port 10110 für TCP und UDP, 2947 für GPSD und
3000 für Signal K. Das Handbuch Ihres Gateways nennt das Protokoll und den Port.

- **NMEA 0183**-Multiplexer und WLAN-Gateways senden meist über TCP oder UDP auf Port 10110.
- **NMEA 2000** erreicht die App über ein Gateway, das die Daten über das Netzwerk sendet, zum
  Beispiel als TCP oder UDP. Wählen Sie **NMEA 2000** als Datenprotokoll, wenn das Gateway
  NMEA-2000-Nachrichten sendet, oder **NMEA 0183**, wenn das Gateway sie umwandelt.
- **Signal K**: Wählen Sie **Signal K** mit der Adresse des Servers.

Tippen Sie auf eine Verbindung, um sie zu ändern, wischen Sie sie nach links, um sie zu
löschen, und schalten Sie sie mit ihrem Schalter aus.

## Senden

Um Daten zu senden, zum Beispiel an einen Autopiloten, schalten Sie in der Verbindung **Ausgabe
auf diesem Port** ein. Bei einer neuen Verbindung ist das aus. Die Einstellungen zum Senden, etwa
das Format, stehen auf der Seite Verbindungen unter **Ausgabe an GPS oder Autopilot**.

## Nicht unter iOS

Serielle, USB- und Bluetooth-Verbindungen sind unter iOS nicht verfügbar.

Zu den Verbindungseinstellungen im Detail siehe
[Connections im OpenCPN-Handbuch](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic)
(auf Englisch).

Weiter: [Gesten](05-gestures.md)
