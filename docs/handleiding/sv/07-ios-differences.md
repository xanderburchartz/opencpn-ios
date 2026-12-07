# Skillnader mot datorversionen

Sjökort, rutter, AIS och plugins fungerar som i OpenCPN på en dator.
[OpenCPN-manualen](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic)
(på engelska) gäller. Den här sidan tar upp det som fungerar annorlunda på en iPhone eller iPad.

## Inställningar i stället för Användarinställningar

**Användarinställningar** heter **Inställningar** och är uppbyggt som iOS-appen Inställningar,
med tio ämnen: Skärminställningar, Sjökort och tidvatten, Skärm, Enheter,
Egen båt och AIS, Rutter och märken, Anslutningar, Varningar och ljud,
Plugins och Om och reparera. Sökfältet högst upp hittar en inställning efter dess namn.

Vissa inställningar från datorn finns inte, eftersom de bara har ett rätt värde på en telefon
eller surfplatta. De är alltid på: OpenGL, mjuk panorering och zoomning, pekskärmsgränssnittet.
Nord upp eller kurs upp ställs in med kompassrutan uppe till höger.

En rad som du raderar i Inställningar står kvar överstruken med **Ångra** tills du trycker
på **Klart**. **Ångra ändringar** högst upp på huvudsidan i Inställningar tar tillbaka alla raderade rader.

## Menyer

Det finns ingen menyrad. Håll kvar fingret på sjökortet för sjökortsmenyn
([Gester](05-gestures.md)). Den visar bara åtgärder för platsen du tryckte på eller objektet
där. Ny rutt, sjökortsgrupper, zoom och överlagren finns i verktygsfältet.

Paneler längst ner på skärmen, som GRIB, AIS-mållistan och autopiloterna, har ett handtag
upptill. Dra i det för att göra panelen större eller mindre, eller nedåt för att stänga den.

## Plugins är inbyggda

iOS låter inte en app läsa in plugins medan den körs, så pluginerna är en del av appen. Det
finns ingen pluginhanterare och du kan inte lägga till andra plugins. Se [Plugins](06-plugins.md).

## Filer

Sjökort, GRIB-filer, spår, VDR-inspelningar och loggar finns i appens egen mapp. I appen Filer
är det **På min iPhone › OpenCPN** eller **På min iPad › OpenCPN**.

För att skicka en rutt, ett spår eller ett märke till en annan enhet öppnar du rutt- och
märkeshanteraren och använder **Dela** längst ned i menyn **⋯** (rulla nedåt om du inte ser det). Den skapar en GPX-fil och öppnar
delningsbladet i iOS (AirDrop, Mail, Spara i Filer).

## Utseende

- Gränssnittet följer enhetens ljusa eller mörka utseende. Sjökortet behåller färgschemat Dag,
  Skymning eller Natt som du väljer. Vid Skymning och Natt är hela gränssnittet rött.
- Texten följer den textstorlek du ställer in i iOS-appen Inställningar. Datorns
  teckensnittsinställningar finns inte.
- Verktygsfältet och rutorna på sjökortet glider undan åt sidan. Tryck på fliken vid kanten
  för att få tillbaka dem ([Gester](05-gestures.md)).

## Sjökortslist och gränser

Under **Inställningar › Skärm › Sjökortslist** finns **Visa list med aktuella sjökort** och **Utökad information**. **Visa sjökortsgränser** under **Inställningar › Skärminställningar** slår sjökortens gränser på och av.

## Inte tillgängligt

- Seriella anslutningar och USB. Data kommer via nätverket eller från enhetens GPS
  ([Anslut båten](04-connections.md)).
- Krypterade o-charts-sjökort. Pluginen o-charts ingår, men tjänsten som dekrypterar dessa
  sjökort gör det inte.

Tillbaka till [innehållet](README.md)
