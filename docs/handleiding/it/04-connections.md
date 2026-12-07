# Collegare la barca

L'app riceve i dati della barca tramite Wi-Fi: da un multiplexer NMEA 0183, da un gateway NMEA
2000 o da un server Signal K. L'iPhone o l'iPad deve essere sulla rete di bordo.

Apra **Impostazioni › Connessioni**. Ogni connessione indica se arrivano dati:
**In ricezione**, **Nessun dato** o **Irraggiungibile**.

## Trovare le fonti

Tocchi **Cerca sorgenti**. L'app ascolta e cerca sulla rete:

- dati NMEA via UDP sulle porte 10110, 2000 e 1458;
- dati NMEA via TCP sulle porte 10110, 2000, 1456, 1457 e 39150, sugli indirizzi della sua
  rete;
- server Signal K.

Selezioni le fonti che desidera e confermi. Vengono aggiunte come connessioni in ingresso, che
ricevono soltanto.

## Aggiungere una connessione manualmente

Tocchi **Aggiungi Connessione** e scelga **Rete (Network)**. Poi imposti:

| Impostazione | Scelga |
|---|---|
| **Protocollo Di Rete** | **TCP**, **UDP**, **GPSD** o **Signal K**, secondo quello che usa il suo gateway o server |
| **Data Protocol** | **NMEA 0183**, oppure **NMEA 2000** per un gateway NMEA 2000 |
| **Indirizzo di Rete (IP)** | l'indirizzo IP del gateway o del server |
| **Porta** | la porta del gateway o del server |

Tocchi **Fatto**. I valori predefiniti sono la porta 10110 per TCP e UDP, 2947 per GPSD e 3000
per Signal K. Il manuale del suo gateway indica quale protocollo e quale porta usa.

- I multiplexer **NMEA 0183** e i gateway Wi-Fi inviano di solito via TCP o UDP sulla porta
  10110.
- **NMEA 2000** arriva all'app tramite un gateway che lo invia sulla rete, per esempio come TCP
  o UDP. Scelga **NMEA 2000** come protocollo dati se il gateway invia messaggi NMEA 2000,
  oppure **NMEA 0183** se il gateway li converte.
- **Signal K**: scelga **Signal K** con l'indirizzo del server.

Tocchi una connessione per modificarla, la faccia scorrere verso sinistra per eliminarla e usi
il suo interruttore per disattivarla.

## Invio

Per inviare dati, per esempio a un pilota automatico, attivi **Output su questa porta** nella
connessione. In una nuova connessione è disattivato. Le impostazioni di invio, come il formato, sono
nella pagina Connessioni, sotto **Uscita verso GPS o pilota**.

## Non disponibile su iOS

Le connessioni seriali, USB e Bluetooth non sono disponibili su iOS.

Per i dettagli delle impostazioni di connessione, consulti
[Connections nel manuale di OpenCPN](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic)
(in inglese).

Avanti: [Gesti](05-gestures.md)
