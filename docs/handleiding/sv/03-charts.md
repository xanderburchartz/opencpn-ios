# Skaffa sjökort

Det finns två sätt att få in sjökort i appen: ladda ner dem med Chart Downloader, eller
använda sjökortsfiler som du redan har i appen Filer. OpenCPN läser samma sjökortsformat som
på datorn, till exempel S-57 ENC, BSB/KAP-rasterkort, CM93 och MBTiles.

## Ladda ner sjökort

Pluginen Chart Downloader är på efter en ny installation.

1. Öppna **Inställningar › Sjökort och tidvatten › Ladda ner sjökort**.
2. Tryck på **Lägg till katalog** och välj en katalog, till exempel en nationell ENC-tjänst.
3. Tryck på katalogen för att öppna den. Använd sökfältet för att hitta ett sjökort.
4. Tryck på molnet bredvid ett sjökort. En ring fylls medan det laddas ner; tryck på ringen
   för att avbryta. En bock visas när sjökortet är aktuellt.

Svep en katalog åt vänster för att redigera eller radera den. **Uppdatera katalog** hämtar
den senaste listan över sjökort.

Nedladdade sjökort hamnar i **OpenCPN › Kaarten** i appen Filer, om du inte har valt en annan
mapp för den katalogen.

## Sjökort från appen Filer

1. Lägg sjökortsmappen i appens egen mapp: **På min iPhone › OpenCPN** (eller **På min
   iPad › OpenCPN**) i appen Filer. Från en Mac kan du kopiera den dit med Finder.
2. Öppna **Inställningar › Sjökort och tidvatten**. Dina sjökortsmappar finns under
   **Mina sjökort**. Tryck på **Lägg till mapp**.
3. Välj mappen.

Mappen behöver inte ligga i appens egen mapp. Du kan också välja en på annan plats
i appen Filer, till exempel under På min iPhone. Appen använder mappen där den ligger; den gör ingen kopia och kan
fortfarande läsa mappen efter en omstart. Varje mapp i listan visar vad den innehåller, till
exempel "ENC · 12 sjökort".

Tryck på en mapp för att se dess sjökort efter typ och för att ta bort den med
**Remove Folder**. Kan appen inte längre läsa en mapp visar listan **No access**. Tryck på mappen och
välj **Choose Folder Again**. Dessa tre texter står ännu på engelska i appen.

När du har lagt till, tagit bort eller ändrat sjökortsfiler trycker du på **Uppdatera sjökort**.
Appen läser då mapparna igen och förbereder ENC-sjökorten.

Du kan också svepa en mapp åt vänster och trycka på papperskorgssymbolen. Mappen blir
överstruken, med **Ångra**. Själva filerna finns kvar.

## Mer

Om sjökortsgrupper, sammanfogning av sjökort och sjökortstyperna, se
[OpenCPN-manualen](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic)
(på engelska).

Nästa: [Anslut båten](04-connections.md)
