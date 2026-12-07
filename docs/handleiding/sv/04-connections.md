# Anslut båten

Appen tar emot data från båten via wifi: från en NMEA 0183-multiplexer, en NMEA 2000-gateway
eller en Signal K-server. Din iPhone eller iPad måste vara ansluten till båtens nätverk.

Öppna **Inställningar › Anslutningar**. Varje anslutning visar om data kommer in:
**Tar emot**, **Ingen data** eller **Onåbar**.

## Hitta källor

Tryck på **Sök källor**. Appen lyssnar och söker i nätverket efter:

- NMEA-data över UDP på portarna 10110, 2000 och 1458;
- NMEA-data över TCP på portarna 10110, 2000, 1456, 1457 och 39150, på adresserna i ditt
  eget nätverk;
- Signal K-servrar.

Markera de källor du vill ha och bekräfta. De läggs till som ingående anslutningar, som bara
tar emot.

## Lägg till en anslutning själv

Tryck på **Lägg till anslutning** och välj **Nätverk**. Ställ sedan in:

| Inställning | Välj |
|---|---|
| **Nätverksprotokoll** | **TCP**, **UDP**, **GPSD** eller **Signal K**, det som din gateway eller server använder |
| **Dataprotokoll** | **NMEA 0183**, eller **NMEA 2000** för en NMEA 2000-gateway |
| **Adress** | gatewayens eller serverns IP-adress |
| **Dataport** | gatewayens eller serverns port |

Tryck på **Klart**. Standardvärdena är port 10110 för TCP och UDP, 2947 för GPSD och 3000 för
Signal K. I manualen till din gateway står vilket protokoll och vilken port den använder.

- **NMEA 0183**-multiplexrar och wifi-gatewayer skickar oftast över TCP eller UDP på port 10110.
- **NMEA 2000** når appen via en gateway som skickar det över nätverket, till exempel som TCP
  eller UDP. Välj **NMEA 2000** som dataprotokoll om gatewayen skickar NMEA 2000-meddelanden,
  eller **NMEA 0183** om gatewayen konverterar dem.
- **Signal K**: välj **Signal K** med serverns adress.

Tryck på en anslutning för att ändra den, svep den åt vänster för att radera den och använd
dess reglage för att stänga av den.

## Sända

För att skicka data, till exempel till en autopilot, slår du på **Skicka data på denna port** i
anslutningen. För en ny anslutning är det avslaget. Inställningarna för att skicka, som formatet,
finns på sidan Anslutningar under **Utdata till GPS eller autopilot**.

## Inte på iOS

Seriella anslutningar, USB och Bluetooth finns inte på iOS.

För anslutningsinställningarna i detalj, se
[Connections i OpenCPN-manualen](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic)
(på engelska).

Nästa: [Gester](05-gestures.md)
