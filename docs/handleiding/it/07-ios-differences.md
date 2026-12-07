# Differenze rispetto al desktop

Le carte, le rotte, l'AIS e i plugin funzionano come in OpenCPN su un computer desktop. Vale il
[manuale di OpenCPN](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic)
(in inglese). Questa pagina elenca ciò che funziona in modo diverso su un iPhone o un iPad.

## Impostazioni al posto di Opzioni

**Opzioni** si chiama **Impostazioni** ed è organizzato come l'app Impostazioni di iOS, con
dieci argomenti: Vedere Carta, Carte e maree, Schermo, Unità di misura,
Propria barca e AIS, Rotte e segni, Connessioni, Avvisi e suoni,
PlugIns e Info e riparazione. Il campo di ricerca in alto trova un'impostazione dal suo
nome.

Alcune impostazioni del desktop non ci sono più, perché su un telefono o un tablet hanno un
solo valore corretto. Sono sempre attive: OpenGL, spostamento e zoom fluidi, l'interfaccia
touch. Nord in alto o rotta in alto si imposta con il riquadro della bussola in alto a
destra.

Una riga che elimina in Impostazioni resta barrata con **Annulla azione** finché non tocca **Fatto**.
**Annulla modifiche** in alto nella pagina principale delle Impostazioni ripristina tutte le righe eliminate.

## Menu

Non c'è una barra dei menu. Tenga premuto sulla carta per il menu della carta
([Gesti](05-gestures.md)). Elenca solo le azioni per il punto premuto o per l'oggetto che vi
si trova. Nuova rotta, gruppi di carte, zoom e i livelli sovrapposti sono nella barra degli
strumenti.

I pannelli nella parte bassa dello schermo, come GRIB, l'elenco dei bersagli AIS e i piloti
automatici, hanno una maniglia in alto. La trascini per ingrandire o ridurre il pannello, o
verso il basso per chiuderlo.

## I plugin sono integrati

iOS non permette a un'app di caricare plugin mentre è in esecuzione, quindi i plugin fanno
parte dell'app. Non c'è un gestore dei plugin e non è possibile aggiungere altri plugin. Veda
[Plugin](06-plugins.md).

## File

Carte, file GRIB, tracce, registrazioni VDR e log si trovano nella cartella dell'app. Nell'app
File è **Sul mio iPhone › OpenCPN** o **Sul mio iPad › OpenCPN**.

Per inviare una rotta, una traccia o un contrassegno a un altro dispositivo, apra il gestore di
rotte e contrassegni e usi **Condividi** in fondo al menu **⋯** (scorra verso il basso se non lo vede). Crea un file GPX e apre il foglio di
condivisione di iOS (AirDrop, Mail, Salva su File).

## Aspetto

- L'interfaccia segue l'aspetto chiaro o scuro del dispositivo. La carta mantiene lo schema
  colori Giorno, Crepuscolo o Notte che lei sceglie. Con Crepuscolo e Notte tutta l'interfaccia
  è rossa.
- Il testo segue la dimensione del testo impostata nell'app Impostazioni di iOS. Le
  impostazioni dei caratteri del desktop non ci sono più.
- La barra degli strumenti e i riquadri sulla carta si nascondono di lato. Tocchi la
  linguetta sul bordo per mostrarli di nuovo ([Gesti](05-gestures.md)).

## Barra delle carte e bordi

In **Impostazioni › Schermo › Barra della mappa** ci sono **Visualizza Barra Carte** e **Informazioni estese**. **Mostra i bordi delle carte** in **Impostazioni › Vedere Carta** attiva e disattiva i bordi delle carte.

## Non disponibile

- Connessioni seriali e USB. I dati arrivano dalla rete o dal GPS del dispositivo
  ([Collegare la barca](04-connections.md)).
- Carte o-charts cifrate. Il plugin o-charts è incluso, ma non il servizio che decifra
  queste carte.

Torna all'[indice](README.md)
