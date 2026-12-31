# Brukerveiledning

Slik brukes NordCAM. [README](../README.md) har oversikten og hvordan programmet bygges, på engelsk.

**Tørrkjør alltid et nytt program på maskinen først.** Se begrensningene nederst.

## Arbeidsflyt

Vinduet er mørkt eller lyst; velg under **Vis → Farger**. Palettene husker hvor du flytter dem.

Knappene øverst åpner og lukker paletter. Verktøy og prosesser ligger til venstre, operasjoner til høyre. **Ballonger** (Ctrl+B) forklarer det musen peker på: knapper, felter, menyer, kolonner og markører. Uten ballonger kommer navnet når musen hviler på noe. **Vis → Navn under ikonene** skriver navnet under hver knapp i palettene.

1. **Dokument**: maskin, materiale, enhet, emne og klaringer. Her ligger også Ny, Åpne og Lagre, og fanene **Chuck og bakker** og **Hjemposisjon**.
2. **Geometri** eller **Solider**: tegn formen, eller importer en modell (STEP, STL, IGES, BREP) og rett den inn mot spindelen.
3. En ny del starter uten verktøy. Dobbeltklikk på en tom plass i verktøylisten for å lage et, eller hent det fra [biblioteket](#bibliotek). Skriv skjærkoden (`CNMG 120408`, `CNMG 432`, `16ER AG60`, `16ER 1.5 ISO`), eller velg skjærform og holder med knappene.
4. Dobbeltklikk på en tom plass i prosesslisten, velg type bearbeiding og så verktøyet. Dialogen til prosessen åpnes. Mangler verktøyet, lager **Nytt verktøy…** ett av riktig type.
   Du kan også åpne **Bearbeiding** og dra en funksjon (Grov, Kontur, Spor, Gjenge, Hull, Avstikk, Legg til G-kode, Utility) og et verktøy til samme plass. Slipp på streken mellom to fliser for å sette inn en ny.
5. Velg det som skal dreies: en form, flere former, en hel modell eller flater på modellen. Se [Dreie direkte på en modell](#dreie-direkte-på-en-modell).
   Den blå linjen er det som kjøres. Dra markørene, eller høyreklikk der de skal stå, om bare en del av formen skal kjøres.
6. **Do It** lager operasjonene. Dobbeltklikk på en operasjon for å få prosessene tilbake, og **Redo** for å erstatte den.
   Nye operasjoner havner sist. Klikk på streken mellom to operasjoner for å legge dem der i stedet, og en gang til for å slå det av.
   Bare banene til de valgte operasjonene vises. **Total tid** står nederst i listen, med kutting, ilgang og verktøyskift når musen hviler på den.
   En tom rute du klikker på, får farge, og **+** lager den nye der.
7. **Simulering** viser kjøringen, også gjenger som ekte skruelinjer. Glidebryteren styrer farten, der 1× er tiden maskinen bruker. Den kan også gjøre det simulerte emnet til en modell.
   Holderen vises sammen med skjæret og blir rød der den treffer emnet. Operasjonen blir også merket rød, og posten spør før den skriver programmet.
8. **Post** skriver NC-programmet og åpner det i editoren som er valgt under Innstillinger.
9. **Rapport** lager [jobbrapporten](#jobbrapport) til den som står ved maskinen.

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

- **Hvit er start, svart er slutt**, og den blå linjen mellom dem er det som kjøres. Hver markør har to håndtak:
  - **firkanten** flytter markøren til en annen linje eller bue
  - **rundingen** flytter punktet langs linjen, også forbi enden, og også når formen er lukket
- **Pilene** ved starten viser retningen. Den blå er den som gjelder. Klikk på den andre for å snu kuttet (Grov og Kontur). Skjæret må kunne skjære den veien; ellers blir det stående materiale. I dialogen heter valget **Retning**.
- **Utenfor formen**: dra rundingen til start eller slutt forbi enden. Linjen fortsetter rett fram, og en bue følger sirkelen sin. Grenser du skriver selv i **Start Z** og **Slutt Z**, går foran markørene.
- **Med et tall**: høyreklikk og velg **Flytt startpunktet til…** eller **Flytt sluttpunktet til…**. Et positivt tall går forbi enden av linjen, et negativt stopper før. Tallet virker også på en linje midt i formen. Kuttet kan da gå inn i det som ligger bak, og blir merket rødt når en ferdig del er valgt. Å gå forbi enden av delen gir ingen alarm.
- **Forbi senter**: ved planing gir et tall på startpunktet hvor langt verktøyet går forbi senterlinjen.
- **De store sirklene** ved formen viser hvor verktøyet går, og den blå er den som er valgt. Klikk på den andre siden for å bytte mellom utvendig og innvendig; prosessene bytter da til et verktøy som passer. Sirkelen midt på setter sentrum av neseradien på selve formen (bare Kontur), så skjæret går en neseradius forbi den. En modell har bare én side.
- **Inngang og utgang** settes hver for seg i Kontur, med radius, vinkel og linje. Buen tangerer formen. Radius 0 gir bare en linje i vinkelen. Uten hake finner programmet korteste frie vei. Skjærer de i formen, blir operasjonen merket rød.

### Målepunkt og siste kutt

- **Banene** tegnes der skjæret berører delen, så et slettekutt ligger på geometrien. NC-koden og koordinatene i simuleringen gjelder fortsatt målepunktet på verktøyet, og på buer og skråflater er det et annet sted. Grovstikking tegnes for målepunktet.
- **Boring** inn i den ferdige delen gir ingen alarm. Kontroller selv diameter og dybde på hullet.
- **75° holdere for C-skjær**: velg C-skjær og så holder **K** for planing (DCKNR) eller **R** for utvendig langsdreiing (DCRNR). R virker også innvendig. Skjæret snus da til 100°-hjørnet, slik det sitter i holderen. Verktøy som er lagret med 80°-hjørnet fra før, endres først når du velger holderen på nytt.
- **Målt til** i verktøydialogen sier hva verktøyet er målt til på maskinen. **Neseradien** er det vanlige. **Krysningspunktet** er de ytterste punktene i X og Z, og brukes når verktøyet står i en vinkel der du ikke får målt på nesen. Punktet er merket i bildet. **Velg det samme som på maskinen**, ellers blir målene feil.
- Heller skjæret framover (liten innstillingsvinkel), stopper grovkuttene før en skulder der hele eggen ville ha skåret, og du får en melding om det. Det gjelder utvendig, innvendig og på plan.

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

### Hente tall fra modellen

Stå i et tallfelt, hold **Alt** og klikk på et punkt, en kant eller en flate. Tallet fylles inn, og musa viser det på forhånd. Hva det blir, følger feltet: et diameterfelt får diameteren, Z får Z sett fra spindelen operasjonen er på, en lengde får lengden på kanten eller flaten (eller dybden fra Z0), en radius får radien og en vinkel får vinkelen mot senterlinjen. Det virker på modeller og geometri i arbeidsområdet.

Noen skrivebord på Linux bruker Alt + klikk til å flytte vinduer. Høyreklikk da i tallfeltet, velg **Hent fra modellen …** og klikk uten Alt.

### Minste hull og levetid

- **Minste hull** i verktøyet er den minste diameteren en borestang kan jobbe i. NordCAM regner den ut fra stangen, uten klaring. Skriv inn Dmin fra katalogen for å bruke den i stedet. Er hullet mindre, blir operasjonen rød.
- **Levetid for en egg** er minutter i kutt. Med den viser **Verktøyliste** og jobbrapporten hvor mange deler en egg rekker til. Tiden i kutt er uten ilgang.

Bruker to operasjoner forskjellige verktøy med samme nummer og suffiks, sier operasjonen fra. Samme verktøy i to B-vinkler er i orden.

### Sammenligne med den ferdige delen

Knappen **Sammenlign med ferdig del** i simuleringen farger emnet: grått er ferdig (innenfor 0,02 mm), blått til lilla er materiale som står igjen, og rødt er kuttet for mye. Under står det mest og hvor det er. Hold musa på kanten av emnet for å lese av tallet der. Gjenger er ikke med, og det bak delen regnes ikke.

### Prosessgrupper

En gruppe er en liste prosesser med verktøy og innstillinger. Fyll prosesslisten, dobbeltklikk på en tom plass og velg **Lagre prosesslisten som gruppe…**. Gruppen ligger siden under typene i det samme vinduet, i alle deler. Verktøy som mangler, blir lagt til. Høyreklikk på en gruppe for å erstatte, gi nytt navn eller slette. **Mappe…** velger hvor gruppene ligger.

### Bibliotek

**Bibliotek** har to faner, **Verktøy** og **Operasjoner**. Velg det du vil ta vare på i listene, og lagre det i en fil.

- Et verktøy legges i delen med dobbeltklikk. Er det der fra før, brukes det som finnes.
- Operasjoner lagres med verktøyene og formene sine. De kan legges sist i operasjonslisten, eller i prosesslisten til bruk på en annen form.
- Filene heter `.ncamtools` og `.ncamops`. **Mappe…** velger hvor de ligger. Velg en nettverksdisk når flere PC-er skal ha det samme biblioteket, eller bruk **Mer → Lag en kopi å dele…**

### Jobbrapport

**Rapport** (også **Fil → Jobbrapport…**) har felter for kunde, ordre, tegning, revisjon, antall, dato, oppspenning og merknader. Resten kommer fra delen: emnet med omtrentlig vekt, chuck og bakker for hver spindel, verktøyene som brukes, operasjonene og tidene. Den kan skrives ut, eller lagres som PDF eller nettside. Det du fyller inn, lagres i delen. **Bilde av arbeidsområdet** tas slik det står, så roter og zoom det først.

### Millimeter og tommer

**Dokument → Enhet** gjelder felter, mål, tabeller og NC-programmet (G21 eller G20). Skjærefarten vises i m/min eller fot/min. Delen beholder størrelsen når enheten byttes.

- Hvert verktøy har sin egen enhet, så verktøy i millimeter og tommer kan brukes i samme del. Nye verktøy får enheten til dokumentet. Verktøy i tommer får også tommekoden på skjæret, for eksempel `CNMG 432`.
- Egen G-kode regnes ikke om.

### To spindler, chuck og bakker

- Med to spindler i MDD vises begge hele tiden, med avstanden mellom dem. **Koordinater** har alltid seks faste systemer: ZX, XY og YZ for **Main** og for **Sub**. De kan ikke endres eller slettes; egne systemer kommer etter dem.
- Velg et **Sub**-system for å jobbe ved motspindelen. Det du tegner, importerer og modellerer der, har Z0 på fronten i motspindelen, og Do It legger operasjonene på motspindelen.
- Motspindelen kan ha **eget emne** (Dokument → Arbeidsområde → Motspindel). Da er den uavhengig av hovedspindelen. Uten eget emne får den delen derfra. Lager du operasjoner på en form ved motspindelen uten Utility, slås eget emne på av seg selv.
- **Dellengde** følger den ferdige delen til du skriver en egen lengde. Kryss av for **Følger den ferdige delen** for å gå tilbake.
- Høyreklikk på en modell og velg **Kopier til den andre spindelen** for å ha den begge steder.
- **Chuck og bakker** i dokumentet har én side for hver spindel: hvilken chuck som står på, typen bakker (myke, harde, høye, segment eller egne mål), radien på den ytre enden av bakkene, hvor langt emnet går inn, og om hver bakke skal plasseres for seg. Bakkene er runde der de ligger mot emnet. Bildet følger tallene.
- Med **Vis og kontroller chucken** på vises chucken hele tiden, gjennomsiktig utenfor simuleringen, og en operasjon blir rød når skjæret eller holderen treffer chuck eller bakker.
- **Utility** overfører delen fra hovedspindel til motspindel, eller tilbake. Den trenger ikke noe verktøy. Hele delen følger med og er emnet på den andre spindelen. Operasjonene etterpå velger spindelen delen står i; feil spindel gir en feilmelding. **Foreslå fra chuckene** regner ut W-posisjonen fra målene i dokumentet og MDD.
- **Avstikk med delen i begge chuckene**: kryss av for **Hold begge chuckene lukket for et avstikk** i Utility, og sett et avstikk som neste operasjon på spindelen som gir fra seg delen. Spindlene roterer sammen mens det kutter, og motspindelen kjører hjem med delen etterpå. Avstikket må gå helt gjennom. Kodene er ikke prøvd på maskinen; se [postprosessor.md](postprosessor.md).
- **Visning → Bare én spindel** skjuler den andre spindelen, og **Kort avstand mellom spindlene** tegner dem nærmere hverandre. Begge endrer bare bildet.
- **Hjemposisjon** skrur egen X og egen Z på hver for seg. Av gir den vanlige hjemposisjonen til maskinen.

### Geometri

- Tastene 1 til 9 følger knappene i geometripaletten. Enter lager elementet, Shift+Enter lager det og fortsetter, Esc går tilbake.
- Linjer og sirkler er hele til de kobles. **Koble / koble fra** trimmer dem der de møtes.
- **Geometry Expert** beskriver en form rad for rad.
- **Geometri fra solider** henter kanter, flater, punkter, hull, snitt, dreid omriss og omriss inn i gjeldende koordinatsystem.
- Koordinatsystemer lages fra en flate, fra tre punkter eller med tall.
- **Mål**: velg funksjonen, klikk på det som skal måles, og klikk der målet skal stå. Dra teksten for å flytte det. Slett med Delete eller ved å dra det til søppelet.
- **Flytt og drei** virker på modeller og geometri i alle akser, med eller uten kopier.

### Arbeidsgrupper, koordinater og modeller

- **Øyet** viser en arbeidsgruppe også når en annen er den gjeldende, og det blir stående slik du setter det.
- **Kategorier**: velg **Ny kategori** i listen over arbeidsgrupper eller koordinater, og dra rader til den. Er en kategori valgt, havner nye der. Koordinater har **Main** og **Sub** fra start.
- Pilen ved **Arbeidsgrupper** og **Koordinater** øverst velger den gjeldende raskt.
- **Body bag** viser et bilde av hver modell. F2 gir modellen et navn. **Egenskaper…** på høyreklikk har navn, materiale, farge, kommentar, mål, volum, vekt, overflate og tyngdepunkt.

### Mus

Venstre velger, Ctrl eller Shift + venstre legger til, midtknappen roterer, høyre (eller Ctrl + venstre, eller Shift + midtknappen) flytter bildet når du drar, og hjulet zoomer. Høyreklikk åpner menyen eller avslutter tegning.

## Maskindefinisjon (MDD)

**Dokument → Rediger MDD…** har spindlene, chuckene og kjølingen til maskinen.

**Spindler** er én eller to, med avstanden mellom spindelnesene når motspindelen står hjemme (1500 mm på i-450H S). Med én spindel er motspindelen og Utility borte fra valgene.

**Chucker** har 8", 10", 12" og 15" fra start. Kryss av for spindlene hver chuck kan stå på; bare de kan velges i dokumentet. Målene er typiske, så rett dem etter dine egne.

**Tid for et verktøyskift** brukes bare til den totale tiden. 10 s er anslått, så mål den på maskinen. Ilgangen er regnet som 20 m/min, også det anslått.

**Kjølevæske**: hver prosess velger fritt blant disse, også flere samtidig:

| Kjøling | Kode | Trykk |
|---|---|---|
| Høytrykkspumpe | M131 | M100 = 10 bar, så 10 bar mer per kode til M106 = 70 bar |
| Utvendig spyling | M8 | |
| Lavtrykk, innvendig spyling | M51 | |

M9 slår av alt. Navn, koder, trykktrinn og hva nye prosesser starter med, kan endres i tabellen. Endringene gjelder alle deler som bruker samme MDD.

### Flytte MDD til en annen PC

MDD er en vanlig fil i mappen `mdd` ved siden av programmet, for eksempel `mdd/mazak-integrex-i450hs.mdd`. Endringer i dialogen lagres i filen.

- Kopier filen til mappen `mdd` på den andre PC-en for å få samme maskin der. Er programmet åpent, start det på nytt.
- Har du flere maskiner, ta en kopi av filen med et nytt navn og velg den under **Dokument → Maskin (MDD)**. Delen husker hvilken MDD den bruker.
- Mangler filen når en del åpnes, sier programmet fra og bruker standarden for Integrex i-450H S.
- Ta med filene dine fra `mdd` og `posts` når du pakker ut en ny versjon.

## Postprosessor

Postene er vanlige tekstfiler i `posts/`. Hver blokk er en mal slik koden skal se ut, og en blokk kan i stedet være en Lua-funksjon når noe er mer komplisert. Alle funksjoner, verdier og koder er forklart i [postprosessor.md](postprosessor.md). Skriptet har ikke tilgang til filer eller systemet.

## Begrensninger

- Program i tommer, krysningspunktet og snudd kutteretning er ikke prøvd på maskinen. Tørrkjør dem først.
- I tommer skrives lengder og mating med opptil 5 desimaler.
- Ilgang som ville gått gjennom emne som står igjen, stopper foran det og fortsetter med mating. Operasjonen sier fra når det skjer.
- Holderen kontrolleres i dreieplanet mot emnet slik det er i øyeblikket, med målene i verktøydialogen. Målene som fylles inn av seg selv, er typiske standardmål; sjekk dem mot holderen. Verktøy uten mål kontrolleres ikke, og det står da i simuleringen.
- Chuck og bakker kontrolleres mot skjæret og holderen når de er slått på i dokumentet, som om bakkene roterer. Målene på chuck og bakker er typiske; segmentbakkene er anslått. Fresehodet og kjøringen til og fra verktøyskift kontrolleres ikke.
- Overføringen skjer med begge spindlene i ro. Overføringen, og avstikk med delen i begge chuckene, er ikke prøvd på maskinen. Turtallsgrensen i avstikket må passe for begge chuckene.
- Stikking er ikke prøvd på maskinen. Hvert lag i «lag for lag» og «drei sidelengs» har samme dybde, så på skrå vegger står det igjen trapper som finkjøringen tar. Undersnitt i spor støttes ikke.
- Venstregjenger, venstreholdere, gjengetapper og API-gjenger støttes ikke. En modell laget av et simulert emne får ikke med gjengesporene.
- Målene på gjengeskjær er typiske verdier. Sjekk dem mot esken til skjæret.
- Fresing er ikke laget ennå. Det er heller ikke flere deler i samme oppspenning eller verktøyskift via mellomposisjoner.
- Klaringsflater for Air og Rapid på geometri lagres og vises, men påvirker ikke verktøybanene.
- Deler som ikke er runde, dreies til formen de dekker når de roterer (hull og fresinger regnes som fylte der noe av snittet har materiale).
