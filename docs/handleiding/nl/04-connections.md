# Je boot verbinden

De app ontvangt gegevens van de boot via wifi: van een NMEA 0183-multiplexer, een NMEA
2000-gateway of een Signal K-server. De iPhone of iPad moet op het netwerk van de boot zitten.

Open **Instellingen › Verbindingen**. Bij elke verbinding staat of er gegevens binnenkomen:
**Ontvangt**, **Geen data** of **Onbereikbaar**.

![Instellingen › Verbindingen met de verbinding Internal GPS](../img/nl/06-connections.jpg)

## Bronnen zoeken

Tik op **Zoek bronnen**. De app luistert en zoekt op het netwerk naar:

- NMEA-gegevens via UDP op poort 10110, 2000 en 1458;
- NMEA-gegevens via TCP op poort 10110, 2000, 1456, 1457 en 39150, op de adressen van je
  eigen netwerk;
- Signal K-servers.

Kies de bronnen die je wilt en bevestig. Ze worden toegevoegd als invoerverbindingen, die
alleen ontvangen.

## Zelf een verbinding toevoegen

Tik op **Nieuwe verbinding toevoegen** en kies **Netwerk**. Stel dan in:

| Instelling | Kies |
|---|---|
| **Netwerkprotocol** | **TCP**, **UDP**, **GPSD** of **Signal K**, wat je gateway of server gebruikt |
| **Dataprotocol** | **NMEA 0183**, of **NMEA 2000** voor een NMEA 2000-gateway |
| **Adres** | het IP-adres van de gateway of server |
| **Datapoort** | de poort van de gateway of server |

Tik op **Gereed**. Standaard is de poort 10110 voor TCP en UDP, 2947 voor GPSD en 3000 voor
Signal K. In de handleiding van je gateway staat welk protocol en welke poort hij gebruikt.

- **NMEA 0183**-multiplexers en wifi-gateways sturen meestal via TCP of UDP op poort 10110.
- **NMEA 2000** komt in de app via een gateway die het over het netwerk stuurt, bijvoorbeeld
  als TCP of UDP. Kies **NMEA 2000** als dataprotocol als de gateway NMEA 2000-berichten
  stuurt, of **NMEA 0183** als de gateway ze omzet.
- **Signal K**: kies **Signal K** met het adres van de server.

Tik op een verbinding om hem te wijzigen, veeg hem naar links om hem te verwijderen, en zet
hem uit met zijn schakelaar.

## Zenden

Om gegevens te sturen, bijvoorbeeld naar een autopilot, zet je in de verbinding **Uitvoer op deze
poort** aan. Bij een nieuwe verbinding staat dat uit. De instellingen voor zenden, zoals het
formaat, staan op de pagina Verbindingen onder **Uitvoer naar GPS of autopilot**.

## Niet op iOS

Seriële, USB- en Bluetooth-verbindingen zijn er niet op iOS.

Voor de verbindingsinstellingen in detail: zie
[Connections in de OpenCPN-handleiding](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic)
(in het Engels).

Volgende: [Gebaren](05-gestures.md)
