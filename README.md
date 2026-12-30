<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="resources/logo/nordcam-text-dark.svg">
    <img src="resources/logo/nordcam-text-light.svg" alt="NordCAM" height="96">
  </picture>
</h1>

CAM for dreiing på Mazak Integrex i-450H S, med arbeidsflyt etter mønster av GibbsCAM. Skrevet i C++23 for Linux og Windows. Grensesnittet finnes på norsk og engelsk.

**Tørrkjør alltid et nytt program på maskinen først.** Se begrensningene nederst.

## Arbeidsflyt

Vinduet er mørkt eller lyst; velg under **Vis → Farger**. Palettene husker hvor du flytter dem.

Knappene øverst åpner og lukker paletter. Verktøy og prosesser ligger til venstre, operasjoner til høyre. **Ballonger** (Ctrl+B) forklarer det musen peker på.

1. **Dokument**: maskin, materiale, emne og klaringer. Her ligger også Ny, Åpne og Lagre, og fanene **Chuck og bakker** og **Hjemposisjon**.
2. **Geometri** eller **Solider**: tegn formen, eller importer en modell (STEP, STL, IGES, BREP) og rett den inn mot spindelen.
3. En ny del starter uten verktøy. Dobbeltklikk på en tom plass i verktøylisten for å lage et. Skriv skjærkoden (`CNMG 120408`, `16ER AG60`, `16ER 1.5 ISO`), eller velg skjærform og holder med knappene.
4. Dobbeltklikk på en tom plass i prosesslisten, velg type bearbeiding og så verktøyet. Dialogen til prosessen åpnes. Mangler verktøyet, lager **Nytt verktøy…** ett av riktig type.
   Du kan også åpne **Bearbeiding** og dra en funksjon (Grov, Kontur, Spor, Gjenge, Hull, Avstikk, Legg til G-kode, Utility) og et verktøy til samme plass. Slipp på streken mellom to fliser for å sette inn en ny.
5. Velg det som skal dreies: en form, flere former, en hel modell eller flater på modellen. Se [Dreie direkte på en modell](#dreie-direkte-på-en-modell).
   Den grønne streken er det som kjøres. Dra markørene, eller høyreklikk der de skal stå, om bare en del av formen skal kjøres.
6. **Do It** lager operasjonene. Dobbeltklikk på en operasjon for å få prosessene tilbake, og **Redo** for å erstatte den.
   Nye operasjoner havner sist. Klikk på streken mellom to operasjoner for å legge dem der i stedet, og en gang til for å slå det av.
   Bare banene til de valgte operasjonene vises.
7. **Simulering** viser kjøringen, også gjenger som ekte skruelinjer. Glidebryteren styrer farten, der 1× er tiden maskinen bruker. Den kan også gjøre det simulerte emnet til en modell.
   Holderen vises sammen med skjæret og blir rød der den treffer emnet. Operasjonen blir også merket rød, og posten spør før den skriver programmet.
8. **Post** skriver NC-programmet og åpner det i editoren som er valgt under Innstillinger.

**Slutt Z** er der skjærspissen stopper. Uten egen grense stopper planing ved endeflaten foran; flytt sluttmarkøren eller skriv en Slutt Z for å gå dypere.

Del og emne kan være en modell eller en arbeidsgruppe: høyreklikk på modellen, eller sett typen i arbeidsgruppen.

### Dreie direkte på en modell

Modellen må være rettet inn mot spindelen med fronten i Z0. Du trenger ikke å tegne geometri.

- **Hele modellen**: klikk på den. Utvendige verktøy følger utsiden, og innvendige følger hullet.
- **Bare noen flater**: velg **Velg flater** under Visning og klikk på flatene, med Ctrl for flere. Markørene settes rundt dem.
- Operasjonen husker modellen. Endres den, regnes formen på nytt, men start og slutt i Z blir stående til du kjører Redo. Dobbeltklikk på operasjonen henter modell og markører tilbake.
- Modellen blir også den ferdige delen. En ferdig del som alt er valgt, brukes fortsatt når ingenting er markert.

En kontur stopper ved sluttmarkøren. Står den i hjørnet ved en skulder, kjøres ikke skulderen; flytt markøren opp for å ta den med. En form som starter bak fronten, lar materialet foran være i fred; står det fortsatt noe der når verktøyet kommer, blir operasjonen merket rød.

### Markører, side og inn- og utgang

- **Utenfor formen**: dra start- eller sluttmarkøren forbi enden. Linjen fortsetter rett fram, og en bue følger sirkelen sin. Grenser du skriver selv i **Start Z** og **Slutt Z**, går foran markørene.
- **Med et tall**: høyreklikk og velg **Flytt startpunktet til…** eller **Flytt sluttpunktet til…**. Et positivt tall går forbi enden av linjen, et negativt stopper før. Tallet virker også på en linje midt i formen. Kuttet kan da gå inn i det som ligger bak, og blir merket rødt når en ferdig del er valgt.
- **Forbi senter**: ved planing gir et tall på startpunktet hvor langt verktøyet går forbi senterlinjen.
- **Sirklene** ved formen viser hvor verktøyet går. Klikk på den andre siden for å bytte mellom utvendig og innvendig; prosessene bytter da til et verktøy som passer. Sirkelen midt på setter sentrum av neseradien på selve formen (bare Kontur), så skjæret går en neseradius forbi den. En modell har bare én side.
- **Inngang og utgang** settes hver for seg i Kontur, med radius, vinkel og linje. Buen tangerer formen. Radius 0 gir bare en linje i vinkelen. Uten hake finner programmet korteste frie vei. Skjærer de i formen, blir operasjonen merket rød.

### Stikking

**Stikkstål** er ett valg i verktøydialogen. Der velger du om stålet stikker **utvendig**, på **plan** eller **innvendig**. I prosessen **Spor** velger du siden under Innkjøring, og programmet tar et stikkstål som passer.

- **Plan**: skriv minste og største diameter for første stikk, slik de står i katalogen. Operasjonen blir merket rød når første stikk i fullt materiale ligger utenfor. Med 0 kontrolleres det ikke.
- **Målt hjørne** er hjørnet som er målt inn på maskinen. Det er merket med en ring i bildet.
- **Grovstikking**: stikk fra én side, fra midten og utover, annethvert stikk med ribbene etterpå, lag for lag, eller stikk og drei sidelengs i hvert lag. De tre første kan ha sponbryting med kort tilbaketrekk eller helt ut.
- **Igjen til finkjøring** gjelder også når finkjøringen er en egen operasjon. Er det ikke plass til skjæret med det som skal stå igjen, stikkes sporet til ferdig mål.
- **Bare finkjøring** følger formen mellom markørene, også der en tidligere operasjon har tatt alt. **Kontur** med stikkstål gjør det samme i et spor med to vegger, når inngang og utgang er av.
- **Finkjøring**: fra begge vegger mot midten, alt i ett kutt, eller ett hjørne først og så resten. Med **Ingen, bare finkjøring** kan et annet stål ta finkjøringen i en egen prosess.
- På plan starter kjøringen på største diameter. **Start ved** snur retningen.
- Marker sporet på modellen eller i geometrien. Er bare sporet tegnet, blir materialet ved siden av stående.

### Prosessgrupper

En gruppe er en liste prosesser med verktøy og innstillinger. Fyll prosesslisten, dobbeltklikk på en tom plass og velg **Lagre prosesslisten som gruppe…**. Gruppen ligger siden under typene i det samme vinduet, i alle deler. Verktøy som mangler, blir lagt til. Høyreklikk på en gruppe for å erstatte, gi nytt navn eller slette. **Mappe…** velger hvor gruppene ligger.

### To spindler, chuck og bakker

- Med to spindler i MDD vises begge hele tiden, med avstanden mellom dem. **Koordinater** har alltid seks faste systemer: ZX, XY og YZ for **Main** og for **Sub**. De kan ikke endres eller slettes; egne systemer kommer etter dem.
- Velg et **Sub**-system for å jobbe ved motspindelen. Det du tegner, importerer og modellerer der, har Z0 på fronten i motspindelen, og Do It legger operasjonene på motspindelen.
- Motspindelen kan ha **eget emne** (Dokument → Arbeidsområde → Motspindel). Da er den uavhengig av hovedspindelen. Uten eget emne får den delen derfra. Lager du operasjoner på en form ved motspindelen uten Utility, slås eget emne på av seg selv.
- **Dellengde** følger den ferdige delen til du skriver en egen lengde. Kryss av for **Følger den ferdige delen** for å gå tilbake.
- Høyreklikk på en modell og velg **Kopier til den andre spindelen** for å ha den begge steder.
- **Chuck og bakker** i dokumentet har én side for hver spindel: hvilken chuck som står på, typen bakker (myke, harde, høye, segment eller egne mål), hvor langt emnet går inn, og om hver bakke skal plasseres for seg. Bildet følger tallene.
- Med **Vis og kontroller chucken** på vises chucken hele tiden, gjennomsiktig utenfor simuleringen, og en operasjon blir rød når skjæret eller holderen treffer chuck eller bakker.
- **Utility** overfører delen fra hovedspindel til motspindel, eller tilbake. Den trenger ikke noe verktøy. Hele delen følger med og er emnet på den andre spindelen. Operasjonene etterpå velger spindelen delen står i; feil spindel gir en feilmelding. **Foreslå fra chuckene** regner ut W-posisjonen fra målene i dokumentet og MDD.
- **Hjemposisjon** skrur egen X og egen Z på hver for seg. Av gir den vanlige hjemposisjonen til maskinen.

### Geometri

- Tastene 1 til 9 følger knappene i geometripaletten. Enter lager elementet, Shift+Enter lager det og fortsetter, Esc går tilbake.
- Linjer og sirkler er hele til de kobles. **Koble / koble fra** trimmer dem der de møtes.
- **Geometry Expert** beskriver en form rad for rad.
- **Geometri fra solider** henter kanter, flater, punkter, hull, snitt, dreid omriss og omriss inn i gjeldende koordinatsystem.
- Koordinatsystemer lages fra en flate, fra tre punkter eller med tall.
- **Mål**: velg funksjonen, klikk på det som skal måles, og klikk der målet skal stå. Dra teksten for å flytte det. Slett med Delete eller ved å dra det til søppelet.
- **Flytt og drei** virker på modeller og geometri i alle akser, med eller uten kopier.

### Mus

Venstre velger, Ctrl eller Shift + venstre legger til, midtknappen roterer, høyre (eller Shift + midtknappen) flytter bildet, og hjulet zoomer. Høyreklikk åpner menyen eller avslutter tegning.

## Maskindefinisjon (MDD)

**Dokument → Maskin (MDD)…** har spindlene, chuckene og kjølingen til maskinen.

**Spindler** er én eller to, med avstanden mellom spindelnesene når motspindelen står hjemme (1500 mm på i-450H S). Med én spindel er motspindelen og Utility borte fra valgene.

**Chucker** har 8", 10", 12" og 15" fra start. Kryss av for spindlene hver chuck kan stå på; bare de kan velges i dokumentet. Målene er typiske, så rett dem etter dine egne.

**Kjølevæske**: hver prosess velger fritt blant disse, også flere samtidig:

| Kjøling | Kode | Trykk |
|---|---|---|
| Høytrykkspumpe | M131 | M100 = 10 bar, så 10 bar mer per kode til M106 = 70 bar |
| Utvendig spyling | M8 | |
| Lavtrykk, innvendig spyling | M51 | |

M9 slår av alt. Navn, koder, trykktrinn og hva nye prosesser starter med, kan endres i tabellen. Endringene gjelder alle deler som bruker samme postprosessor.

## Postprosessor

Postene er vanlige tekstfiler i `posts/`. Hver blokk er en mal slik koden skal se ut, og en blokk kan i stedet være en Lua-funksjon når noe er mer komplisert. Alle funksjoner, verdier og koder er forklart i [docs/postprosessor.md](docs/postprosessor.md). Skriptet har ikke tilgang til filer eller systemet.

## Bygge

Linux trenger CMake, Ninja, Open CASCADE 7.9, Qt 6.7 eller nyere, Clipper2, Lua og GoogleTest:

    cmake --preset release && cmake --build --preset release
    ctest --test-dir build/release -j8
    build/release/src/app/nordcam

Windows bruker vcpkg og `--preset windows`. **Det er ikke prøvd ennå.**

`--preset sanitize` bygger kjernen med minnekontroll (ASan og UBSan); legg til `-DNORDCAM_GUI=ON` for å ta med vinduet. Egne modeller og NC-programmer til test ligger i `testdata/privat/`, som git ignorerer; testene som trenger dem hoppes over når de mangler.

## Begrensninger

- Holderen kontrolleres i dreieplanet mot emnet slik det er i øyeblikket, med målene i verktøydialogen. Målene som fylles inn av seg selv, er typiske standardmål; sjekk dem mot holderen. Verktøy uten mål kontrolleres ikke, og det står da i simuleringen.
- Chuck og bakker kontrolleres mot skjæret og holderen når de er slått på i dokumentet, som om bakkene roterer. Målene på chuck og bakker er typiske; segmentbakkene er anslått. Fresehodet og kjøringen til og fra verktøyskift kontrolleres ikke.
- Overføringen skjer med begge spindlene i ro. Overføring med roterende, synkroniserte spindler og avstikk med delen i begge chuckene er ikke laget. Den er ikke prøvd på maskinen.
- Stikking er ikke prøvd på maskinen. Hvert lag i «lag for lag» og «drei sidelengs» har samme dybde, så på skrå vegger står det igjen trapper som finkjøringen tar. Undersnitt i spor støttes ikke.
- Venstregjenger, venstreholdere, gjengetapper og API-gjenger støttes ikke. En modell laget av et simulert emne får ikke med gjengesporene.
- Målene på gjengeskjær er typiske verdier. Sjekk dem mot esken til skjæret.
- Fresing er ikke laget ennå. Det er heller ikke tommer, flere deler i samme oppspenning eller verktøyskift via mellomposisjoner.
- Klaringsflater for Air og Rapid på geometri lagres og vises, men påvirker ikke verktøybanene.
- Deler som ikke er runde, dreies til formen de dekker når de roterer (hull og fresinger regnes som fylte der noe av snittet har materiale).
