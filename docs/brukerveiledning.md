# Brukerveiledning

Slik brukes NordCAM. [README](../README.md) har oversikten og hvordan programmet bygges, på engelsk.

**Tørrkjør alltid et nytt program på maskinen først.** Se begrensningene nederst.

## Arbeidsflyt

Vinduet er mørkt eller lyst; velg under **Vis → Farger**. Vinduet, listene på sidene og palettene står der du hadde dem sist, med samme størrelse. **Vindu → Sett palettene tilbake** gir dem den første plassen igjen. Er en dialog høyere enn skjermen, får den et rullefelt. Musehjulet ruller den, og endrer bare tallet i feltet du holder på med.

Knappene øverst åpner og lukker paletter. Verktøy og prosesser ligger til venstre, operasjoner til høyre. **Ballonger** (Ctrl+B) forklarer det musen peker på: knapper, felter, menyer, kolonner og markører. Uten ballonger kommer navnet når musen hviler på noe. **Vis → Navn under ikonene** skriver navnet under hver knapp i palettene.

1. **Dokument**: maskin, materiale, enhet, emne og klaringer. Her ligger også Ny, Åpne og Lagre, og fanene **Chuck og bakker** og **Hjemposisjon**.
2. **Geometri** eller **Solider**: tegn formen, eller importer en modell (STEP, STL, IGES, BREP) og rett den inn mot spindelen.
3. En ny del starter uten verktøy. Dobbeltklikk på en tom plass i verktøylisten for å lage et, eller hent det fra [biblioteket](#bibliotek). Skriv skjærkoden (`CNMG 120408`, `CNMG 432`, `16ER AG60`, `16ER 1.5 ISO`), eller velg skjærform og holder med knappene.
4. Dobbeltklikk på en tom plass i prosesslisten, velg type bearbeiding og så verktøyet. Dialogen til prosessen åpnes. Mangler verktøyet, sier vinduet hva prosessen trenger, og **Nytt verktøy…** lager ett av riktig type. Henter du det fra biblioteket mens vinduet er åpent, kommer det rett i listen.
   Du kan også åpne **Bearbeiding** og dra en funksjon (Grov, Kontur, Spor, Gjenge, Hull, Avstikk, Legg til G-kode, Utility) og et verktøy til samme plass. Slipp på streken mellom to fliser for å sette inn en ny.
5. Velg det som skal dreies: en form, flere former, en hel modell eller flater på modellen. Se [Dreie direkte på en modell](#dreie-direkte-på-en-modell).
   Den blå linjen er det som kjøres. Dra markørene, eller høyreklikk der de skal stå, om bare en del av formen skal kjøres.
6. **Do It** lager operasjonene. Dobbeltklikk på en operasjon for å få prosessene tilbake, og **Redo** for å erstatte den. Se [Do It og Redo](#do-it-og-redo).
   Nye operasjoner havner sist. Klikk på streken mellom to operasjoner for å legge dem der i stedet, og en gang til for å slå det av.
   Tar utregningen tid, viser et lite vindu hvor langt den er kommet, se [Mens operasjonene regnes](#mens-operasjonene-regnes).
   Bare banene til de valgte operasjonene vises. **Total tid** står nederst i listen, med kutting, ilgang og verktøyskift når musen hviler på den.
   En tom rute du klikker på, får farge, og **+** lager den nye der.
   Uten kommentar står navnet på verktøyet på flisen, og en operasjon på motspindelen har **Motspindel** foran. Ballongen har side, fart, mating, kuttdybde og tid.
7. **Simulering** viser kjøringen, også gjenger som ekte skruelinjer. Glidebryteren styrer farten, der 1× er tiden maskinen bruker. Den kan også gjøre det simulerte emnet til en modell.
   Under **Simuler** velger du alle operasjonene eller bare én, se [Simulere én operasjon, og stoppe underveis](#simulere-én-operasjon-og-stoppe-underveis).
   Holderen vises sammen med skjæret og blir rød der den treffer emnet. Operasjonen blir også merket rød, og posten spør før den skriver programmet.
8. **Post** skriver NC-programmet og viser det. **Åpne i editor** åpner det i editoren som er valgt under Innstillinger. Se [NC-programmet](#nc-programmet).
9. **Rapport** lager [jobbrapporten](#jobbrapport) til den som står ved maskinen.

**Slutt Z** er der skjærspissen stopper. Uten egen grense stopper planing ved endeflaten foran; flytt sluttmarkøren eller skriv en Slutt Z for å gå dypere.

Del og emne kan være en modell eller en arbeidsgruppe: høyreklikk på modellen, eller sett typen i arbeidsgruppen.

### Do It og Redo

- Den grønne **Do It** lager nye operasjoner. Den oransje **Redo** erstatter de operasjonene som er valgt til høyre.
- Knappen øverst i prosessdialogen gjør det som står på den: **Do It** når ingen operasjon er valgt, og **Redo 3** når den erstatter operasjon 3. Fjern merkingen av operasjonene for å få Do It.
- Står det **Endret, trykk Redo** på en operasjon, er prosessen eller markørene endret siden operasjonen ble laget. Operasjonen og NC-programmet har de gamle tallene til du trykker Redo. Det vises når alle operasjonene fra den samme Do It er valgt, og ikke når du har valgt en annen form eller et annet verktøy.
- Har operasjonen låste data, beholder Redo turtallet, matingen, kjølevæsken og kommentaren. Da sier statuslinjen fra.
- Lager Do It akkurat de samme operasjonene en gang til, sier statuslinjen fra. Ctrl+Z angrer.

### Tallfelter

- Skriv gjerne et regnestykke: `30-2,5`, `12/3`, `2*(4+1)` eller `1 3/8`. Det regnes ut når du trykker Enter eller går ut av feltet, i enheten feltet viser. Komma og punktum er det samme, også i et tall du limer inn. Det virker også i tabellene, og i felt for hele tall når svaret er et helt tall.
- Et tegn til slutt blir tatt bort, så `40+` er 40. Er resten ikke ferdig, deler det på 0, eller er svaret utenfor det feltet tillater, kommer tallet som sto der før, tilbake.
- Hvert tallfelt i prosessene forklarer hva det måler, og om det er i radius eller på diameteren. Hold musen over feltet.

### Bildene i vinduene

Verktøyvinduet, dreieprosessene, emnet og chucken har et bilde med målene på. Målet lyser mens du står i feltet, og et klikk på målet går til feltet.

- **Grå tall** er regnet ut for deg, og er ikke skrevet inn. I dreieprosessene viser **Start Z**, **Slutt Z** og grensene i X det markørene gir nå. Setter du haken, starter feltet med det tallet.
- I **Kontur (fres)** og **Grov (fres)** med **Formen ligger: Automatisk** står dybden og overflaten slik de blir for det som er valgt. Det du hadde skrevet selv, kommer tilbake når du velger noe annet enn automatisk.
- Linjene under feltene har tallene som følger av valgene: turtall og mating i minuttet, antall dybder, hvor spissen av boret ender, og hvor store ryggene blir i dreiing.

### Filene til delen

Delen lagres i én fil av typen `.ncam`, med modeller, verktøy og operasjoner.

- **Siste deler** i **Fil**-menyen, og pilen ved **Åpne**, har de ti siste delene. Er filen slettet, går den ut av listen når du velger den. Er disken borte, blir den stående til disken er tilbake.
- **Etter et krasj eller strømbrudd:** Det du ikke har lagret, skrives til en egen fil senest to minutter etter endringen. Delen selv røres ikke. Neste gang NordCAM starter, kan du hente endringene tilbake. De er ikke lagret i delen før du lagrer. Det du holder på å skrive i en dialog, er ikke med før dialogen er lukket.
- **Fil → Tidligere versjoner…** har delen slik den var før hver gang du lagret. De ti siste beholdes, og den siste fra hver av de ti siste dagene. Lagrer du igjen uten å ha endret noe, kommer det ingen ny. Den du åpner, blir delen når du lagrer, og den du hadde, havner i den samme listen. Listen følger navnet og mappen til filen. Flytter du filen, starter den på nytt.
- **Verktøybanene lagres i filen**, også de utdaterte, og er der med en gang når du åpner delen igjen. De regnes ut på nytt hvis noe annet har endret filen, hvis maskindefinisjonen er en annen, eller hvis en ny NordCAM regner på en annen måte. Lagrer du mens det regnes, kommer banene inn i filen når de er ferdige. Filer med mye fresing blir større.
- Er delen endret av et annet vindu eller program siden du åpnet den, spør NordCAM før den lagres over.
- Er filen laget i en nyere NordCAM, med noe som endrer NC-koden og som denne ikke kjenner, blir den ikke åpnet. Det gjelder også biblioteket og prosessgruppene. Ellers blir delen åpnet, og NordCAM sier fra at det som er nytt i den, går tapt hvis du lagrer den her. Oppdater alle PC-ene som deler en mappe, samtidig.

Kopiene ligger i datamappen til brukeren: `~/.local/share/NordCAM/NordCAM` på Linux og `%APPDATA%\NordCAM\NordCAM` på Windows, i mappene `recovery` og `versions`. De er på samme PC, så ta sikkerhetskopi av delene dine et annet sted også.

### Mens operasjonene regnes

Når du endrer noe, regnes bare operasjonene du har endret. De andre beholder verktøybanen de har. Dreiing er ferdig med en gang, mens fresing kan ta noen sekunder, og fresing direkte på en modell lenger. Er det mer enn omtrent et halvt sekund igjen, viser et lite vindu operasjonen, hva som gjøres med den, og hvor langt alt sammen er kommet i prosent. Prosenten står også nederst i listen over operasjonene.

- Operasjoner etter den du endret, kan være laget ut fra et emne som nå er et annet. De merkes **Utdatert**. Banen vises fortsatt, men den er den gamle, så ikke stol på simuleringen eller merkene til en utdatert operasjon.
- Trykk **Beregn** under operasjonene, eller F5, for å regne ut de utdaterte. Det samme ligger i **Rediger → Beregn de utdaterte operasjonene**.
- **Post** skriver aldri en utdatert bane. Den spør, og regner dem ut først.
- Angrer du endringen, er de riktige igjen uten å regnes ut.
- Endrer du emnet, den ferdige delen eller oppspenningen, blir alle utdatert. Et endret verktøy gjelder bare operasjonene som bruker det. Kommentarer og kjøling endrer ingen bane.
- **Rediger → Beregn alle operasjonene på nytt** regner ut alt fra begynnelsen.
- Du kan jobbe videre imens. Endrer eller angrer du noe, stopper utregningen og starter på nytt med endringen.
- Programmet husker hvor lang tid hver operasjon tok, så lenge det er åpent. Første gang er det anslått, så linjen kan gå litt ujevnt.
- Lukk vinduet hvis det er i veien. Da er det borte til utregningen er ferdig. Drar du det til et annet sted, åpnes det der neste gang.
- Første gang **Do It**, **Bruk som ferdig del** eller **Bruk som emne** må lese en detaljert modell, viser vinduet **Leser modellen**. Da venter programmet til det er ferdig før du kan klikke igjen. Til dreiing leses alle unntatt de mest detaljerte modellene allerede når du velger dem, uten vinduet.

### Velge på modellen

Hold musen over modellen. Det et klikk tar, lyser opp, og teksten ved musen sier hva det er, med mål.

| Mus | Velger |
|---|---|
| Klikk | En flate, et helt hull eller en kant |
| Dobbeltklikk | Det som hører sammen: alle hull som er like, en lomme med veggene, eller hele konturen |
| Tre klikk | Hele modellen |
| Ctrl eller Shift + klikk | Én til, eller én mindre |
| Tab | Det neste under musen, også bak modellen. Klikk for å ta det |
| Dra en ramme mot høyre | Det som er helt innenfor |
| Dra en ramme mot venstre | Også det rammen berører |

Etter et øyeblikk sier statuslinjen nederst hva et dobbeltklikk vil ta.

Linjen over arbeidsområdet velger hva et klikk tar. **Auto** følger prosessen som venter: hull til boring og gjengefresing, flater til dreiing, og hele konturen til fresing når du peker på en kant. Velg **Flater**, **Hull**, **Konturer**, **Kanter**, **Punkter** eller **Modeller** for å ta bare det. Det som er valgt, blir stående når du bytter. **Legg til** er det samme som å holde Ctrl, og teksten til høyre sier hva som er valgt.

- **På modellen…** er en liste over alle hull, plane flater, diametre og radier, sortert etter størrelse. Hold musen over en linje for å se hvor det er, og klikk for å velge.
- **Høyreklikk** har **Under musen**, med alt som ligger der, og **Velg sammen med den**, med det som hører sammen.
- Geometri i en annen arbeidsgruppe er grå. Dobbeltklikk på den for å gjøre den arbeidsgruppen til den gjeldende.
- **Slett** fjerner bare modeller som er valgt som helhet.
- Er en hel lomme valgt, freses bunnen. Er bare veggene valgt, eller et hull, brukes linjen ved foten av dem.

### Dreie direkte på en modell

Modellen må være rettet inn mot spindelen med fronten i Z0. Du trenger ikke å tegne geometri.

- **Hele modellen**: klikk tre ganger på den. Utvendige verktøy følger utsiden, og innvendige følger hullet.
- **Bare noen flater**: klikk på flatene, med Ctrl for flere. Markørene settes rundt dem. Se [Velge på modellen](#velge-på-modellen).
- Operasjonen husker modellen. Endres den, regnes formen på nytt, men start og slutt i Z blir stående til du kjører Redo. Dobbeltklikk på operasjonen henter modell og markører tilbake.
- Modellen blir også den ferdige delen. En ferdig del som alt er valgt, brukes fortsatt når ingenting er markert.

En kontur stopper ved sluttmarkøren. Står den i hjørnet ved en skulder, kjøres ikke skulderen; flytt markøren opp for å ta den med. Går formen ned i en hals mellom markørene, følger skjæret med så langt vinkelen på det rekker, og operasjonen sier fra om det som blir stående. En form som starter bak fronten, lar materialet foran være i fred; står det fortsatt noe der når verktøyet kommer, skjæres det med mating, og operasjonen får gult merke.

### Markører og side

- **Hvit er start, svart er slutt**, og den blå linjen mellom dem er det som kjøres. Markørene følger veien verktøyet går, uansett hvordan formen er tegnet:
  - **utvendig** fra fronten og innover mot chucken
  - **innvendig** fra åpningen og innover
  - **plan** fra utsiden og inn mot senter
- Hver markør har to håndtak:
  - **firkanten** flytter markøren til en annen linje eller bue
  - **rundingen** flytter punktet langs linjen, også forbi enden, og også når formen er lukket
- Du drar markørene hver for seg. Drar du den ene forbi den andre, flytter den andre seg med til neste hjørne, så hvit fortsatt er start.
- **Sett markørene tilbake**: høyreklikk på formen for å begynne på nytt med plassene de hadde først.
- **En lukket form**, som et tverrsnitt av en ring, og en modell kjøres på én side: utsiden, hullet eller planet foran. Dra markørene videre rundt formen for å ta med mer.
- **I et hull** på en modell eller en lukket form står sluttmarkøren der den minste diameteren slutter. Klaring bak den er med, men et rom som er mer enn 6 mm større i diameter, er det ikke. I **Spor** går markørene helt til bunnen av hullet.
- **Et hull med bunn** som er boret først: kjeglen etter boret tas også. Ryggen av bommen går da ofte i kjeglen på den andre siden, og programmet sier at holderen treffer arbeidsstykket. Ta kjeglen med et bor med flat spiss eller en fres først, eller stopp foran den med **Slutt Z**.
- **Planing av en ring** går helt inn til senter når emnet er massivt, og stopper ved hullet når emnet har et. En form som starter bak Z0, planes bare mellom markørene. Et spor deler fronten, og **Kontur** kjører da den delen markørene står på.
- **Pilene** ved starten viser retningen. Den blå er den som gjelder. Klikk på den andre for å snu kuttet (Grov og Kontur). Da bytter hvit og svart plass. Skjæret må kunne skjære den veien; ellers blir det stående materiale. I dialogen heter valget **Retning**.
- **Utenfor formen**: dra rundingen til start eller slutt forbi enden. Linjen fortsetter rett fram, og en bue følger sirkelen sin. Grenser du skriver selv i **Start Z** og **Slutt Z**, går foran markørene.
- **Med et tall**: høyreklikk og velg **Flytt startpunktet til…** eller **Flytt sluttpunktet til…**. Et positivt tall går forbi enden av linjen, et negativt stopper før. Tallet virker også på en linje midt i formen. Kuttet kan da gå inn i det som ligger bak, og blir merket rødt når en ferdig del er valgt. Å gå forbi enden av delen gir ingen alarm.
- **Forbi senter**: ved planing gir et tall på sluttpunktet hvor langt verktøyet går forbi senterlinjen.
- **De store sirklene** ved formen viser hvor verktøyet går, og den blå er den som er valgt. Klikk på den andre siden for å bytte mellom utvendig og innvendig; prosessene bytter da til et verktøy som passer. Sirkelen midt på setter sentrum av neseradien på selve formen (bare Kontur), så skjæret går en neseradius forbi den. En modell og en lukket form har bare én side, så der velger du utvendig eller innvendig i prosessen.

### Inn- og utkjøring

**Spor**, **Grov** og **Kontur** har boksen **Inn- og utkjøring**. Den bestemmer hvordan verktøyet går fra verktøybyttet til kuttet, og fra det siste kuttet til der det kan gå hjem. **Vei inn** og **Vei ut** velges hver for seg:

| Valg | Slik går verktøyet |
|---|---|
| **Automatisk, klar av delen** | Det vanlige valget. Programmet finner en vei der verken skjæret eller holderen treffer arbeidsstykket eller chucken. |
| **X først, så Z** | Inn: X går til diameteren for kuttet foran delen, og så går Z inn. Ut: X går ut først. |
| **Z først, så X** | Inn: Z går på plass utenfor delen, og så går X inn. Ut: Z går ut foran delen først. |
| **Rett på, X og Z sammen** | Begge aksene går samtidig fra et sted foran og utenfor delen. |
| **Egne punkter** | Spissen går gjennom punktene du gir. |

- **Egne punkter** starter med veien verktøybanen har nå, så du endrer bare det du vil. Skriv X og Z, eller dra de gule (inn) og røde (ut) firkantene i bildet. Et punkt fester seg til X eller Z på punktet ved siden av, så én akse går om gangen. Trykk **Redo** etterpå. **Fra verktøybanen** henter punktene fra banen på nytt.
- På vei inn er Z på plass før X kommer inn til det første punktet. Fra det siste punktet går verktøyet rett til kuttet.
- På vei ut går X hjem fra det siste punktet, og så Z.
- En vei du har valgt, kjøres slik den er. Operasjonen blir rød når skjæret eller holderen treffer arbeidsstykket eller chucken. Holderen kontrolleres bare når målene er skrevet i verktøyet.
- Når X og Z går samtidig i ilgang, er det ikke sikkert at maskinen følger en rett linje. Hold god avstand, eller flytt én akse om gangen.
- Mellom kuttene finner programmet alltid veien selv.
- Bommer og planstikkstål kommer inn forfra og går ut forfra, aldri rundt baksiden av delen. Det gjelder også når ingen chuck er valgt, og når holderen ikke har mål. Egne punkter som går en annen vei, gjør operasjonen rød.
- Materiale som ville vært i veien for holderen senere i kuttet, skjæres bort med mating på vei inn. Da får operasjonen en merknad.

**Egen inngang** og **Egen utgang** er en linje og en bue inn på formen og ut av den, med radius, vinkel og linje. Buen tangerer formen. Radius 0 gir bare en linje i vinkelen. Uten hake finner programmet korteste frie vei. Skjærer de i formen, blir operasjonen merket rød. De gjelder Kontur, og finkuttet i Grov og Spor. I et spor som finkjøres fra begge vegger, får begge veggene dem.

### Målepunkt og siste kutt

- **Banene** tegnes der skjæret berører delen, så et slettekutt ligger på geometrien. NC-koden og koordinatene i simuleringen gjelder fortsatt målepunktet på verktøyet, og på buer og skråflater er det et annet sted. Grovstikking tegnes for målepunktet.
- **Side av formen**: de store sirklene ved formen velger om verktøyet går utenfor, med nesesentrum på formen eller innenfor. Sirkelen lengst fra materialet er den vanlige. På plan skjærer verktøyet neseradien forbi formen når den midterste er valgt, og dobbelt så mye når den innerste er valgt. Du får en melding om det. På en lukket form, som en ring, er utenfor alltid bort fra ringen. Er formen kort på skjermen, står sirklene lenger ut, så markørene ikke dekker dem. En modell og en lukket form har materiale bak flaten, så utvendig og innvendig kan du der velge siden flaten vender mot og på formen.
- **Boring** inn i den ferdige delen blir oppdaget når den ferdige delen er en modell, se [Fresing og boring mot den ferdige delen](#fresing-og-boring-mot-den-ferdige-delen). Er den tegnet, må du kontrollere diameter og dybde på hullet selv.
- **75° holdere for C-skjær**: velg C-skjær og så holder **K** for planing (DCKNR) eller **R** for utvendig langsdreiing (DCRNR). R virker også innvendig. Skjæret snus da til 100°-hjørnet, slik det sitter i holderen. Verktøy som er lagret med 80°-hjørnet fra før, endres først når du velger holderen på nytt.
- **Målt til** i verktøydialogen sier hva verktøyet er målt til på maskinen. **Neseradien** er det vanlige. **Krysningspunktet** er de ytterste punktene i X og Z, og brukes når verktøyet står i en vinkel der du ikke får målt på nesen. Punktet er merket i bildet. **Velg det samme som på maskinen**, ellers blir målene feil.
- Har du skrevet en grense der kuttene i **Grov** starter, og det står emne utenfor den, blir det første kuttet dypere enn skjæredybden. Da blir operasjonen rød. Drei bort det utenfor først, eller flytt grensen.
- Heller skjæret framover (liten innstillingsvinkel), stopper grovkuttene før en skulder der hele eggen ville ha skåret. Det gjelder utvendig, innvendig og på plan. **Grov** sier ikke fra om det, så se på emnet i simuleringen.

### Stikking

**Stikkstål** er ett valg i verktøydialogen. Der velger du om stålet stikker **utvendig**, på **plan** eller **innvendig**. I prosessen **Spor** velger du siden under Innkjøring, og programmet tar et stikkstål som passer.

- **Plan**: skriv minste og største diameter for første stikk, slik de står i katalogen. Operasjonen blir merket rød når første stikk i fullt materiale ligger utenfor. Med 0 kontrolleres det ikke.
- **Målt hjørne** er hjørnet som er målt inn på maskinen. Det er merket med en ring i bildet.
- **Grovstikking**: stikk fra én side, fra midten og utover, annethvert stikk med ribbene etterpå, lag for lag, eller stikk og drei sidelengs i hvert lag. De tre første kan ha sponbryting med kort tilbaketrekk eller helt ut.
- **Igjen til finkjøring** gjelder også når finkjøringen er en egen operasjon. Er det ikke plass til skjæret med det som skal stå igjen, stikkes sporet til ferdig mål.
- **Bare finkjøring** følger formen mellom markørene, også der en tidligere operasjon har tatt alt. **Kontur** med stikkstål gjør det samme i et spor med to vegger, når egen inngang og utgang er av.
- **Finkjøring**: fra begge vegger mot midten, alt i ett kutt, eller ett hjørne først og så resten. Med **Ingen, bare finkjøring** kan et annet stål ta finkjøringen i en egen prosess.
- På plan starter kjøringen på største diameter. **Start ved** snur retningen.
- Marker sporet på modellen eller i geometrien. Er bare sporet tegnet, blir materialet ved siden av stående.

**Dynamisk: åpne midten, hjørnene til slutt** er laget for dype og brede spor. Bruk helst et fullradiusskjær som tåler å gå sidelengs. Ingen kutt blir tykkere enn laget, heller ikke i hjørnene.

1. **Midten åpnes først.** Skjæret går fram og tilbake i tynne lag. Det ruller ned fra den ene veggen og opp ved den andre på en bue, og stopper før det rører dem. Hvert lag begynner og slutter med tynn spon.
2. **Vegger og hjørner tas til slutt, én side om gangen.** Hver vegg tas ovenfra og ned i ett kutt. Hjørnet under tas så med mindre og mindre buer til det er skarpt. Disse kuttene går bare nedover veggen og ut langs bunnen, så kraften går inn i verktøyet.

- **Dybde på hvert lag** er det tykkeste kuttet i hele sporet. Den settes til 15 % av bredden når du velger strategien. Er laget tykkere enn neseradien, får du en melding.
- **Radius inn og ut av kuttet** er 1,25 ganger skjærbredden når du ikke skriver noe selv, og mindre der sporet er smalt. Hjørnene starter med samme radius.
- **Raskere mating for tynne spon** øker matingen så sponen blir så tykk som tallet i **Mating**, opptil tre ganger. Den følger hvor mye av eggen som skjærer, så buene og hjørnene får sin egen mating.
- Uten **Kjør begge veier** kuttes alle lagene i samme retning, med en ilgang tilbake for hvert lag.
- Trinn og skrå vegger tas med i samme spor. Deler sporet seg, åpnes hver del for seg, og hjørnene tas fortsatt til slutt.
- En side uten vegg kjøres rett inn og ut. Har et annet verktøy åpnet midten, gjøres den ene siden ferdig før den andre.
- Der sporet er nesten like smalt som skjæret, stikkes det rett ned.
- Tallene bygger på det skjærprodusenter oppgir generelt. De er ikke prøvd på maskinen, så start forsiktig og tørrkjør først.

### Materiale som står igjen etter grovdreiing

**Grov** går rett inn forfra. Er **Grovdrei underskjæringer** av, blir materiale bak en ansats stående, og operasjonen får gult merke. Da tar **Kontur** alt sammen i ett kutt. Den får gult merke når det er mye mer enn et finkutt (2,5 mm, som er anslått), og rødt når kuttet er dypere enn to tredeler av skjæreggen. Kryss av for underskjæringer, eller grovdrei det med et annet verktøy først.

### Måter å grovdreie på

Under **Strategi** i prosessen **Grov** velger du **Måte å kutte på**:

- **Rette lag** går rett langs emnet, det ene under det andre.
- **Dynamisk, for runde skjær** tar tynne lag som ruller inn i emnet og ut av det på buer. Skjæret møter aldri en skulder med hele eggen. Hjørnene tas til slutt. Bruk lag på 5 til 15 % av skjærdiameteren. Velger du måten med for dype lag, settes dybden til 10 %.
- **Følger formen** er for støpte og smidde emner. Hvert lag ligger litt lenger ute enn det neste.

Disse valgene er av fra starten:

- **Kjør begge veier** kutter også på vei tilbake. Det krever et rundt eller nøytralt skjær. Operasjonen får gult merke når skjæret nesten ikke har klaring den veien.
- **Skrå annethvert lag** flytter stedet på eggen der overflaten treffer, så skjæret ikke får et hakk der. Det ene laget går fra halv til hel dybde, og det neste er rett. Det blir omtrent en tredel flere kutt.
- **Raskere mating for tynne spon** vises for runde skjær. Matingen blir da tykkelsen på sponen. Ved 10 % av skjærdiameteren går det 1,65 ganger så raskt, og ved 25 % 1,15 ganger. Det blir aldri mer enn tre ganger. Det siste stykket før en skulder går med vanlig mating.

Et rundt skjær får gult merke når skjæredybden er over en fjerdedel av diameteren.

### Stopp for nytt skjær

**Stopp for nytt skjær** i **Grov** skifter egg før den er utslitt. Velg **Etter en lengde i inngrep** eller **Etter en tid i inngrep**, og skriv hvor lenge én egg varer. Lengden måles rundt emnet, slik den står i tabeller for levetid.

- Verktøyet kjører fri og hjem, spindel og kjøling stopper, og programmet stopper med M0. Så fortsetter kuttet fra samme sted.
- Skiftet kommer mellom to kutt når det neste ville blitt for langt. Et kutt som er lengre enn én egg varer, deles. Kuttene i **Dynamisk** deles aldri, og operasjonen sier fra når et av dem er for langt.
- Mål den nye eggen eller kontroller offsetet før du kjører videre.

Dette er ikke prøvd på maskinen, så tørrkjør den første gangen.

### Kontur i flere kutt og stopp for å måle

Under **Antall kutt** i prosessen **Kontur** kan formen tas i flere kutt:

- **Kutt til ferdig mål** er antallet, og **Mellom kuttene** er hvor mye det er mellom dem, rett ut fra flaten. Med 0,1 mm tar det siste kuttet 0,2 mm på diameteren. Kuttene legges på det som operasjonen skal la stå igjen. Operasjonen før må la stå mer enn dette, ellers går kuttene før det siste i luften. Er det trangt, for eksempel i et spor, blir det færre kutt, og operasjonen sier fra.
- **Ekstra kutt på ferdig mål** kjører det siste kuttet om igjen, og tar det som er igjen fordi verktøyet eller delen har bøyd seg.
- **Stopp for å måle før siste kutt** gjør at **Do It** lager to operasjoner: kuttene før det siste, og det siste kuttet. Mellom dem kjører verktøyet hjem, spindelen stopper, og programmet stopper med M0. Programmet skriver hvilke diametere du skal måle, og hvor mye det siste kuttet tar. Flisen viser de samme diameterne når musen står over den. Avviker målet, retter du offsetet til verktøyet på maskinen og kjører videre. Verktøyet kalles opp på nytt etter stoppet, så det nye offsetet blir brukt. Høyreklikk operasjonen og velg **Operasjonsdata…** for å gjøre stoppet valgfritt (M1). Spindelen stopper da også.

Diameterne gjelder rette sylindere som er lengre enn 1 mm. På endeflaten, og på former med bare skråflater og buer, skriver programmet bare hvor mye det siste kuttet tar. En flate der det ikke var noe å skjære før stoppet, er ikke med, og operasjonen får gult merke.

Har du valgt flere former, er det ett stopp for alle. Deaktiverer eller sletter du operasjonen som har stoppet, sier den andre fra at stoppet mangler.

### Bryte skarpe hjørner

**Skarpe hjørner** i **Kontur** og **Grov** gir de skarpe hjørnene på formen en **Fas 45°** eller en **Radius**, uten at du tegner den. **Størrelse** er hvor mye fasen tar langs hver side av hjørnet, eller radien. I **Grov** gjøres det av **Sluttkutt langs formen**.

- Det gjelder hjørner som peker ut av materialet, både utvendig, i hull og på endeflater, og bare mellom rette linjer. Et hjørne mot en bue blir stående.
- Hjørner som er mindre skarpe enn 110°, blir stående. En fas som alt er tegnet, blir derfor ikke rørt.
- Der formen går ned igjen bak hjørnet, for eksempel bakerst på en flens, blir det stående skarpt.
- Hjørnet foran på delen blir brutt også når startmarkøren står på det. Skal det være skarpt, flytter du startmarkøren litt inn på linjen, eller skriver en **Start Z** bak hjørnet.
- Andre hjørner må ligge mellom markørene, med plass til neseradien foran seg. Operasjonen sier fra når et hjørne ligger for nær starten. Hjørnet der sluttmarkøren står, blir stående skarpt.
- Ved planing er det kantene på endeflaten som brytes. Ytterkanten tar en utvendig kontur.
- Fasen tar like mye langs begge sidene, så den er 45° bare når hjørnet er rett.
- **Grov** bryter ikke hjørner som ligger bak en høyere del av formen, for eksempel i et spor. Bruk **Kontur** til dem.
- Er det ikke plass til fasen, eller kommer skjæret bare til en del av hjørnet, sier operasjonen fra.
- Sammenligningen med den ferdige delen regner de brutte hjørnene som riktige, når operasjonen ikke lar det stå igjen sletmonn.
- Valget finnes ikke for stikkstål. Det er ikke prøvd på maskinen, så tørrkjør den første gangen.

### Lange spon

**Bryt sponen** i **Grov** og **Kontur** får skjæret til å slippe emnet med jevne mellomrom, så sponen ikke blir for lang. Det er avslått fra starten av.

- **Lengste spon** er i meter. Programmet regner ut hvor langt verktøyet kan gå før det slipper, etter matingen og diameteren. På stor diameter slipper det oftere. Linjen under viser hvor ofte det blir på Ø50.
- **Tilbaketrekk som bryter den** er hvor langt skjæret går tilbake og ut før det mater inn igjen.
- I **Kontur** kan hvert slipp gi et merke i flaten.
- Der det ikke er plass til å slippe, for eksempel rett ved en skulder, slipper skjæret litt lenger fram.
- Stikkstål bryter sponen på sin egen måte i **Spor**, så der vises ikke valget.

NC-koden for flere kutt, stopp for å måle og sponbryting er ikke prøvd på maskinen. Tørrkjør den første gangen.

### Avstikk

Under **Før delen løsner** i prosessen **Avstikk** bestemmer du hva som skjer på slutten:

- **Saktere i de siste** er hvor mye av veien inn som går med lavere mating, i radius. Det regnes fra der delen løsner: sluttdiameteren, eller hullet når delen har et. **Mating der** er hvor mange prosent av matingen som er igjen. Vanlig er 4 mm og 50 %, også når det stikkes i steg.
- **Største turtall der** hindrer at spindelen går for fort når delen løsner. Turtallet er fast (G97) til verktøyet er ute igjen. Med **Ingen endring** er det som før.
- **Fas på den ferdige delen** bryter kanten ved den ferdige flaten med 45°. Skjæret stikker litt dypere enn fasen, går ut, kutter fasen med hjørnet og stikker så av delen. En stor fas tas i flere kutt. Sammenligningen med den ferdige delen regner fasen som riktig, også når den ikke er tegnet.

Koden for lavere turtall og fas er ikke prøvd på maskinen. Tørrkjør den først.

### Gjenger i dreiing

- Med **Diameter fra den valgte formen** leser vinduet av formen med en gang den er valgt, og sier hvilken standardgjenge det er, for eksempel M20x1.5, hvor bunnen av gjengen blir, og kjernen. Passer ikke stigningen til noen standardgjenge, står det i gult.
- **Skjærehastighet** og **Turtall** følger hverandre. Turtallet følger også diameteren til du skriver det selv.
- **Innløp** er hvor langt foran gjengen verktøyet starter, så aksen har full fart når skjæret møter emnet. Automatisk er det klaringen, og minst to omdreininger av gjengen. Linjen under viser hvor langt det blir, og matingen i mm/min. Et innløp under én omdreining gjør operasjonen rød.
- **Minste kutt** og **Brattere enn flanken** gjelder når **Bruk gjengesyklusen i maskinen** er av. Minste kutt hindrer at grovkuttene blir så tynne at skjæret gnir. Sletkuttet er så tykt som **Sletmonn**. Med 0,5 til 1° brattere enn flanken får den bakre eggen også kutte litt.

### Boring i steg

Med et tall i **Sponbryting** velger du under **Mellom hvert steg** om boret går **Helt ut**, som får sponene ut av et dypt hull, eller har **Kort tilbaketrekk**, som bare bryter sponen og er raskere. Stegene skrives ut ett for ett i programmet.

### Bore videre i et hull

Når et annet bor har vært i hullet, trenger ikke boret å mate hele veien fra overflaten. **Matingen starter** i **Hull** og **Hull (fres)** bestemmer hvor det går fra ilgang til mating:

- **Ved overflaten** er det vanlige.
- **Der hullet slutter** finner dybden fra operasjonene før denne, også når borene har ulik spissvinkel, og følger med når du endrer dem. Er det flere hull i operasjonen, gjelder det grunneste. Er det ikke noe hull der, starter boret ved overflaten, og operasjonen sier fra.
- **På dybde** bruker tallet i **Start på dybde**, målt til spissen fra samme overflate som dybden. Er hullet for grunt eller for trangt, blir operasjonen rød.

Ilgangen stopper så langt før den dybden som **Klaring** sier. **Hull** i dreiing ser bare hull som er dreid eller boret i dreiing, og ikke hull laget med **Hull (fres)** i senterlinjen. På store deler er tynne bor for små til å følges i simuleringen, og da sier operasjonen fra. Når boret går helt ut for hvert steg, går det helt ut av hullet også her. Valget finnes ikke for senterbor, gjenging, brotsjing og spiral.

NC-koden med start nede i hullet er ikke prøvd på maskinen, så tørrkjør den første gangen.

### Verktøyvinduet

- **Hele verktøyet** i bildet viser også holderen, ut til det den er festet i. Det gjør bildet også mens du skriver et mål på holderen.
- Bytter du type eller form, husker vinduet målene du hadde, og de kommer tilbake når du går tilbake til den typen.
- Under bildet står hvilke operasjoner som bruker verktøyet. En endring gjelder dem også.
- Gul tekst sier fra når et annet verktøy har samme T-nummer og undernummer, når spindelretningen er en annen enn på de andre verktøyene av samme type, og når stangen ikke har plass til så dypt spor innvendig.
- Ballongen på verktøyflisen sier hva verktøyet er: type eller freseform, mål, innstillingsvinkel, B, M203 eller M204, holder og kommentar. Det samme står som en svak linje under navnet i **Ny prosess** og **Bibliotek**.

### Senterbor

**Senterbor** er et eget valg i verktøydialogen, med form **A** (60°), **B** (60° med beskyttelsesfas på 120°) og **R** (radius). Velg **Standardstørrelse**, så fylles målene inn etter ISO 866, ISO 2540 og ISO 2541. Lengden på tappen og radien på form R har et slingringsmonn i standarden, og her brukes midten av det. Mål boret hvis dybden er viktig.

I prosessen **Hull** skriver du enten **Dybde til spissen** eller **Diameter ved endeflaten**. Det andre tallet regnes ut. Går boret dypere enn konusen, får du en melding. Turtallet og matingen som foreslås, er anslått.

### Freseverktøy

Trykk **Fresing** øverst i verktøydialogen, og velg formen: endefres, radiefres med hjørneradius eller kule, hjørnefres, planfres, høymatingsfres, fasefres, lollipop, gjengefres med én eller flere tenner, skivefres og T-sporfres, svalehalefres, hjørnerundingsfres, konisk fres, gjengetapp, brotsj, utboringsstål eller egen profil. NC-bor lages som vanlig bor med riktig spissvinkel. På en fresemaskin vises bare fresing og bor.

- **Mål.** Når du endrer diameteren, følger skjærlengde, skaft, hals og antall tenner med til du har skrevet dem selv. Målene er vanlige verdier, så sjekk dem mot verktøyet ditt.
- **Skjæredata.** Skriv skjærehastighet og mating per tann, så vises turtall og mating i minuttet. Turtallet stopper på grensen for fresespindelen i MDD. **Typiske verdier** fyller inn anslag for hardmetall i materialet i dokumentet. Bruk tabellen fra produsenten når du har den.
- **Gjengefres.** Tannen regnes ut fra gjengeform, stigning og om gjengen er innvendig eller utvendig. Med én tann oppgir du minste og største stigning.
- **Høymatingsfres.** Tegnes med radiusen den skal programmeres med, ikke med den virkelige formen på skjæret.
- **Egen profil.** Skriv punktene i tabellen, eller tegn halve verktøyet med aksen langs H, radien langs V og spissen til venstre, velg formen og trykk **Fra tegningen**.

Verktøyene kan lagres i biblioteket som andre verktøy. De kan ikke brukes i dreieprosessene. Foreløpig brukes de i **Hull (fres)**, **Kontur (fres)**, **Grov (fres)** og **Gjenge (fres)**.

### Hull med fresespindelen

**Hull (fres)** borer, senterborer, gjenger, brotsjer, utborer og freser hull med verktøyet i fresespindelen, både på Integrex og på en fres.

1. Legg et bor eller et freseverktøy og **Hull (fres)** på prosesslisten.
2. Marker hullene: punkter eller sirkler i geometrien, eller hull, kanter eller hele modellen. Trykk **Fra det markerte**. Finnes det flere slags hull, velger du gruppen i listen. Den som passer til verktøyet, står først. Du kan også skrive X, Y og C i tabellen, eller la den stå tom og bare trykke **Do It** med hullene markert, se [Flere verktøy i de samme hullene](#flere-verktøy-i-de-samme-hullene).
3. **Verktøyet kommer** er **I fronten (B0)**, **Fra siden (B90)** eller **Skrått**, se [Skrått plan med B-aksen](#skrått-plan-med-b-aksen). Fra siden er X avstanden fra Z0 og innover delen, og Y er avstanden til siden for senterlinjen.
4. Velg arbeid og dybde. Dybden er til full diameter eller til spissen. For senterbor og fasefres kan du skrive diameteren i overflaten i stedet.

- **Dybden på hullet i modellen** er haket av i nye prosesser. Da får hvert hull den dybden det har i modellen, til full diameter. Hull som går tvers igjennom, får i tillegg det som står i **Forbi et hull som går gjennom**, så hele spissen kommer ut. Skriver du en dybde selv, går haken bort, og tallet gjelder for alle hullene. Et hull som går over i et trangere hull, som under hodet på en skrue, regnes ikke som gjennomgående. Punkter og sirkler har ingen dybde, og bruker alltid tallet. Valget finnes ikke for senterbor, fasefres og gjengetapp.
- **Rotasjon** gjentar alt i operasjonen på flere vinkler av C-aksen, med C-aksen låst. Oppgi første plass, **antall plasser i alt** og graden mellom dem, eller fordel dem jevnt. Bildet viser plassene sett forfra, og teksten har vinklene som C-aksen går til.
- **Frese hullet i spiral** går rundt og nedover og tar en runde i bunnen til slutt. Et verktøy som ikke skjærer over senter, må ha et hull å gå ned i, og programmet varsler når det ville stått igjen en kjerne. Er hullet mer enn dobbelt så vidt som fresen, står det igjen en kjerne i midten. Bruk en større fres, eller **Grov (fres)**.
- **Gjenge** bruker stigningen til gjengetappen, så matingen følger turtallet.
- **Matingen starter** lar boret gå i ilgang ned i et hull som alt er boret, se [Bore videre i et hull](#bore-videre-i-et-hull).
- **Fart og kjøling** regner om mellom skjærehastighet og turtall, og mellom mating per tann og mating i minuttet. Forslagene er anslag.
- Programmet varsler når et hull ligger utenfor emnet, når skaftet eller holderen treffer emnet, når verktøyet treffer chuck eller bakker, og når Y går utenfor vandringen i MDD.
- Når samme hull lages på flere vinkler, skrives de én gang som underprogram i NC-koden.

#### Flere verktøy i de samme hullene

Legg for eksempel senterbor, bor og gjengetapp på prosesslisten, la stedene stå tomme, marker hullene eller hele modellen, og trykk **Do It**:

- Et bor, en brotsj eller en spiral tar hullene med den diameteren verktøyet lager. En gjengetapp tar hullene som bores for den, ellers hull med diameteren til gjengen eller til kjernehullet. Boret før tappen kan være litt større enn kjernehullet i modellen.
- Verktøy som ikke passer til noen av hullene, for eksempel senterboret eller et mindre bor, går i alle hullene som de andre verktøyene tar.
- Hull med ulik dybde eller overflate blir hver sin operasjon. Senterbor og fasefres tar alle hullene i samme overflate i én operasjon, og begynner øverst når hullet har trinn.
- Dybden til en gjenge må du skrive selv. Se over den når hullene ikke er like dype.
- Linjen nederst i vinduet sier hvilke hull det ble, for eksempel «4 × ⌀8, dybde 20».
- Passer ingen av verktøyene, brukes den største gruppen som verktøyet går ned i. Er verktøyet bredere enn alle hullene, sier programmet fra, og ingenting blir laget.
- Åpner du operasjonene igjen, får hver dybde sin egen prosess på listen. Da lager **Redo** alle sammen på nytt.

**Legg til fra det markerte** lar dybden og overflaten stå. Har de nye hullene en annen dybde, går haken bort, og skjemaet sier fra. Da må du se over tallene, eller lage disse hullene for seg.

Simuleringen gir rød feil når gjengetappen ikke har noe hull å gå ned i, eller når hullet er for trangt eller for kort for spissen av tappen.

#### Hulloppskrift: alle verktøyene på én gang

Hulloppskriften finner verktøyene og regner ut dybdene selv, og viser alt før noe blir laget.

1. Marker modellen, noen av hullene, eller sirkler og punkter i geometrien.
2. Velg **Hulloppskrift…** i menyen **Bearbeiding**, eller knappen **Hulloppskrift** når du lager en ny prosess. Markerer du noe annet mens vinduet er åpent, trykker du **Fra det markerte**.
3. Se over listen. Like hull står sammen, og under dem står verktøyene i den rekkefølgen de skal gå. Velg hva hullene skal bli: **Bore**, **Bore og brotsje**, **Bore og gjenge**, **Bore og frese gjenge**, **Frese i spiral** eller **Utelat**. For en gjenge velger du også størrelsen.
4. Trykk **Do It**, eller **Legg i prosesslisten** når du vil endre noe først. Det som ligger på prosesslisten fra før, blir byttet ut. Operasjonene som er laget, blir stående.

Reglene øverst gjelder alle hullene, og huskes til neste gang:

- **Senterbor først** bruker det bredeste senterboret som ikke setter merke rundt hullet, og går ikke dypere enn hullet.
- **Fas i munningen, bredere med** er hvor mye bredere fasen er enn hullet eller gjengen, i diameter. 0,5 gir en fas på 0,25. Er fasen tegnet i modellen, blir den som på tegningen, og da må fasefresen ha samme vinkel. Under et annet hull og i en avrundet munning blir det ingen fas. Det blir det heller ikke når spissen av fresen ville gått ned i bunnen.
- **Forbi et hull som går gjennom** er hvor langt boret går ut på den andre siden, med full diameter.
- **Plass under gjengetapp eller brotsj** er avstanden fra spissen av tappen til bunnen av det borede hullet. Er hullet for grunt, sier oppskriften fra. I et hull som går gjennom, går boret lenger i stedet.
- **Sponbryting når dypere enn** er regnet i antall diametre. 0 er aldri.

Oppskriften følger disse reglene:

- Forslaget kommer fra diameteren og verktøyene i delen. **Se over det**, for modellen sier ikke hvilke hull som har gjenge eller pasning:
  - Har du en brotsj eller et utboringsstål med samme diameter, og et bor før det, blir hullet boret og brotsjet.
  - Er diameteren den som bores før en gjenge du har tapp til, blir hullet gjenget. 6,8 blir for eksempel M8. Gjengefres blir bare foreslått når hullet er tegnet med diameteren mellom gjengene.
  - Ellers blir hullet boret. Finnes ikke boret, men en endefres som passer og når ned, blir det frest i spiral.
- Et bredere hull over et smalere, som for hodet på en skrue, freses i spiral så det blir flatt i bunnen. Er det dypere enn det er bredt, kan det også bli brotsjet eller gjenget. Det smale hullet bores først, fra toppen.
- Like hull som ligger ulikt i delen, for eksempel med og uten plass til et skruehode, får hver sin linje. Et hull tvers gjennom en aksel bores fra siden der det er bredest.
- Et spor inne i et smalere hull blir utelatt, for verktøyet kommer ikke til.
- Finnes det ikke noe bor før en gjenge, kan en endefres ta hullet i spiral.
- Mangler et verktøy, står det hvilket. Hullet blir da ikke laget, men de andre blir det. Mangler bare senterboret eller fasefresen, lages hullet uten.
- Hull midt i fronten er utelatt når spindelen kan dreie, for de bores med **Hull** i dreiing.
- Hull fra sirkler og punkter har ingen dybde, og et punkt har ingen diameter. Da skriver du tallene på linjen.
- Åpner du vinduet igjen med de samme hullene, står valgene som da du lukket det. Er noe annet markert, hentes de nye hullene.
- Hull som lages på samme måte, blir én operasjon. Hvert verktøy gjør seg ferdig med alle hullene før det neste begynner: senterbor, bor, endefres, fasefres, og til slutt gjengetapp og brotsj.
- Fart, mating og kjøling kommer fra verktøyet og fra [dine egne startverdier](#egne-startverdier), som når du lager prosessen selv.

NC-koden er den samme som når prosessene lages hver for seg, men se over dybdene i simuleringen før du kjører.

### Kontur med fresespindelen

**Kontur (fres)** freser langs en form: utvendig, innvendig eller med senteret på linjen, i fronten eller fra siden.

1. Legg et freseverktøy og **Kontur (fres)** på prosesslisten.
2. Marker formen: sammenkoblet geometri, eller flater og kanter på en modell. Planet følger av det du markerer. Det må være fronten, eller rett inn fra siden.
3. Markørene setter start, slutt og side, som i dreiing. Trykk på pilen for å bytte mellom medfresing og motfresing, eller velg **Freseretning** i vinduet. På en lukket form er start og slutt samme sted. Dra den svarte bakover langs formen for å frese bare en del av den.
4. Velg dybder, og trykk **Do It**.

**Bunnen av en lomme:** velg bunnen, eller linjen ved foten av en vegg, og trykk **Do It** i en ny prosess. Konturen går da på den frie siden av veggen, fra overflaten av emnet og ned til foten. Veggene rundt freses innvendig og øyer utvendig, med hver sin operasjon. Hull i bunnen og former som er for små for verktøyet, blir utelatt, og statuslinjen sier hvor mange. På en åpen flate gjelder siden og dybden som står i vinduet.

**Form og dybde**
- **Formen ligger** i overflaten, i bunnen av kuttet, eller et annet sted som du skriver selv. **Automatisk** bruker en flate eller kant på en modell som bunn og starter på overflaten av emnet.
- Dybden deles jevnt i kutt som ikke er større enn det du skriver. Siste kutt kan ha egen dybde. I **Egne dybder** kan du skrive hver dybde selv, for eksempel `5; 9; 12`.
- **Start over flaten** flytter starten av det første kuttet opp. Bruk den når emnet står høyere enn overflaten, eller når en rampe eller spiral skal begynne i luften. Dybden måles fortsatt fra overflaten, og den ekstra høyden fordeles på kuttene. 0 starter i overflaten. Egne dybder kan også ligge over den, med minus foran, for eksempel `-2; 3; 6`. Feltet er likt i **Grov (fres)** og **Dynamisk (fres)**. Med en fasefres brukes det ikke.
- **Ned i spiral** går nedover hele veien rundt en lukket form, og tar en runde til i bunnen.
- **Fas:** velg en fasefres. Da skriver du bredden på fasen og hvor langt spissen skal gå under den. Dybden og avstanden regnes ut, og bildet viser skjæret mot kanten.

**Vegg og inngang**
- **Kutt sidelengs** tar veggen i flere omganger. **Nullkutt** er ekstra runder på ferdig mål. **Forbi starten** er hvor langt verktøyet går forbi startpunktet på en lukket form.
- **Utvendige hjørner** kan rulles rundt eller kjøres ut til spissen.
- **Saktere i innvendige radier** setter ned matingen, så matingen ved skjæret blir den samme som på rett linje.
- Inngang og utgang er en linje og en bue som tangerer formen. De regnes ut så de får plass, eller du kan skrive dem selv.
- Skal fresen ned på samme sted flere ganger, går den i ilgang til 0,5 mm over der den har vært før, og mater videre derfra.
- **Ned langs formen** ramper ned i stedet for å gå rett ned. Er rampen brattere enn det verktøyet tåler, får du en gul tekst. Med flere dybder fortsetter rampen der forrige dybde sluttet. Med **Radiuskorreksjon** må inngangen kjøres på hver dybde. Da freser verktøyet seg bort til neste inngang før det går dypere, og er det ikke plass til det, får operasjonen en merknad. Verktøy som ikke skjærer over senter, må ha ramp, spiral eller en plass å gå ned, og programmet varsler ellers.
- **Radiuskorreksjon** skriver G41 eller G42. Se [Senter eller kant av fresen](#senter-eller-kant-av-fresen).

**Rekkefølge og finkutt** (alt er av i en ny prosess)
- **Eget finkutt:** de andre kuttene lar litt stå igjen på veggen, og finkuttet tar det med sin egen mating. Det tas én gang i full dybde, eller på hver dybde. Med full dybde må skjæret nå helt ned. Programmet sier fra når verktøyet tar mot veggen over mer enn tre ganger diameteren.
- **Først:** alle sidekuttene på hver dybde, eller alle dybdene for hvert sidekutt.
- **Kjør begge veier langs en åpen form** kutter også på vei tilbake. Halvparten av kuttene er da motfres. Virker ikke med G41 og G42.
- **Lengre i starten** og **Lengre i slutten** forlenger en åpen form rett fram.
- **Bare det et større verktøy lot stå igjen** freser bare hjørnene og de smale stedene der det større verktøyet ikke kom til.
- **Tykkelse på veggen** er for tynne vegger. Linjen du velger er den ene siden, og den andre ligger så langt unna. Begge sidene tas på hver dybde før den neste, så veggen støttes lengst mulig.
- **Veggen heller** gir en skrå vegg uten 3D-modell. Hver dybde blir et trinn, og vinduet viser hvor brede trinnene blir.

På **Vegg og inngang** kan utvendige hjørner også kjøres **forbi og rundt i luften**, så de blir skarpe. Inngangen og utgangen kan ha egen mating. **Igjen på veggen** kan være under 0, for eksempel -0,02, når korreksjonen skal ligge i operasjonen.

**Jevn ut banen, G61.1** står på **Fart og kjøling** i alle freseprosessene. Tallet i **Strategi (P)** velger en av strategiene som er satt opp i styringen, for eksempel `G61.1P5`. Den slås på etter innkjøringen og av med G64 etter siste kutt. Den skrives ikke i dreiing. Kodene står i [MDD](#maskindefinisjon-mdd), så en annen maskin viser sin egen kode. Ikke prøvd på maskinen.

**Rotasjon** gjentar konturen på flere vinkler av C-aksen, som for hull. Programmet varsler når verktøyet er for stort for en innvendig radius, når inngangen eller utgangen går inn i formen, og når skaft eller holder treffer emnet.

### Grovfresing

**Grov (fres)** freser ut et område: en lomme med øyer, materialet rundt en form, en plan flate, eller [en hel modell](#frese-direkte-på-modellen). Området kan ligge i fronten eller på siden.

1. Legg en fres og **Grov (fres)** på prosesslisten.
2. Marker lukkede former: sammenkoblet geometri, eller flater og kanter på en modell. En form inni en annen er en øy, men hull i en flate som freses, er ikke øyer. Ved planing kan du la være å markere noe, og da tas hele emnet.
3. Velg område, dybde, sideforflytning og vei ned, og trykk **Do It**.

**Område og dybde**
- **Innenfor formen**, **Rundt formen, ut til emnet**, **Planing over formen eller hele emnet** eller **Direkte på modellen**.
- Med **Formen ligger: Automatisk** er en flate eller kant på en modell bunnen, og dybden regnes ut fra emnet. Geometri ligger på overflaten, og da skriver du dybden.
- Bildet viser banen med tallene du har valgt.

**Kutt og inngang**
- **Bane:** ringer fra midten og ut, ringer fra veggen og inn, rader frem og tilbake, rader én vei, ringer i én spiral, eller rett ned side om side. Radene kan ha en vinkel. **Rader, én vei** holder samme freseretning hele veien.
- **Åpne sider** er sider uten vegg. Fresen går forbi dem og går helst ned der. I tegnet geometri er elementene som er merket som **Luft**, åpne, og fresen holder seg innenfor alle de andre. På en modell er sidene av en flate åpne der ingenting står ved siden av. Hak av for **Sider ved kanten av emnet er åpne** for å åpne dem også.
- **Vei ned:** automatisk, spiral, rampe langs kuttet, rett ned, eller i et hull som er der. Hullet kan hentes: velg det i arbeidsområdet, og trykk **Fra det markerte**. Da står det også om verktøyet går ned i det. Er det flere rom, gjelder hullet bare for det rommet det ligger i, og fresen går ned i spiral i de andre. Automatisk starter fra en åpen side når det finnes en, ellers i spiral der det er plass, og ellers med rampe.
- **Inngang og utgang langs veggen:** hak av når operasjonen også finfreser veggen. Det siste kuttet langs veggen starter og slutter da på en bue som tangerer den, på hver dybde. Du skriver radius, vinkel og linje. Fresen går inn der det er plass til begge, nærmest mulig der den er. Er det trangt, blir de mindre, og programmet sier fra. Uten hake går fresen rett til veggen. Velg **Ringer, fra midten og ut** når veggen skal bli fin, for da tas den til slutt. Skal du bruke G41 eller G42, bruker du **Kontur (fres)**.
- **Restfresing:** haker du av for **Bare det et større verktøy lot stå**, og skriver diameteren på det verktøyet, freses bare hjørnene og de trange stedene det ikke nådde. **Bare der det står igjen emne** bruker simuleringen i stedet, og tar det som faktisk står igjen etter operasjonene foran. På vegger ser ikke simuleringen mindre enn omtrent 0,3 mm på et lite emne, og over 1 mm på et veldig stort, så det som er tynnere, blir stående der.

- **Ringer i én spiral** går fra ring til ring uten trinn. Er det en øy, en åpen side eller et smalt sted der, kjøres det i ringer, og programmet sier fra.
- **Rett ned, side om side** er stikkfresing, for dype steder og lange verktøy. Kraften går langs verktøyet. Skjærene må kutte i bunnen, og en fres som ikke skjærer over senter, trenger et hull eller en åpen side å starte fra.

**Hjørner og mating** – alt her er av fra start
- **I fullt kutt** og **I hjørner** setter ned matingen til en andel der det er mer inngrep.
- **Radius i hjørnene** runder ringene og svingene mellom radene. Kuttet langs veggen beholder hjørnene.
- **Rull inn i radene utenfra** lar rader som starter utenfor emnet, komme inn på en bue. Det er snillere mot vendeskjær.
- **Hold holderen klar av emnet** holder verktøyet unna veggene der holderen ville truffet. Det som står igjen, må tas med et lengre verktøy, og programmet sier fra.
- **Veien ned:** det første kuttet kan starte å mate høyere oppe når emnet er ujevnt. Spiralen ned kan ha et eget turtall, og verktøyet kan vente til spindelen har fått det vanlige igjen.
- **På trinnene opp** og **Laveste trinn** gjelder når du freser direkte på modellen: mer mating på de tynne trinnene, og de laveste kan hoppes over.
- **I kuttet** viser inngrepsvinkel, tykkeste spon, avvirkning og effekt. Effekten er anslått ut fra materialet.
- Med en høymatingsfres viser **Høymating** hvor tykk sponen egentlig er, og hvilken dybde og mating som passer. **Bruk denne dybden og matingen** fyller dem inn.

**Fres resten med et mindre verktøy** i menyen til en operasjon lager den neste prosessen for deg, med den største fresen som er liten nok. Se over, og trykk **Do It**.

**Grov** passer til brede kutt som ikke er dype: planfreser, hjørnefreser og høymatingsfreser. **Dynamisk** passer til hele pinnefreser med lange skjær.

Programmet varsler når verktøyet er for stort for en del av området, og når sideforflytningen er så bred at det blir stående rygger.

### Dynamisk fresing

**Dynamisk (fres)** tømmer et område med tynne kutt i full dybde. Den åpner opp alt først, og tar så hjørnene:

1. **Åpner opp.** Fra veien ned blir fresen i kuttet i én lang spiral, som går over fra en sirkel til formen på området. Rundt en form og fra åpne sider går spiralen inn utenfra. Så tas resten av rommet, ett tynt lag om gangen.
2. **Tar hjørnene ett for ett.** Hvert hjørne blir ferdig før det neste, med mindre og mindre svinger.
3. **Går langs veggene** der lagene lot stå små rygger.

Mellom kuttene går fresen ut på en bue, løfter seg litt og svinger tilbake til neste kutt der det allerede er frest, uten skarpe knekker.

Områdene velges som i grovfresing: lommer med øyer, materialet rundt en form, åpne sider, spor og restfresing.

- **Sideforflytning** er hvor bredt kuttet er. Forslaget er 10 % av fresen. Dybden foreslås til skjærelengden, men ikke mer enn to ganger diameteren.
- **Raskere mating for tynne spon** øker matingen til sponen er så tykk som i et kutt på halve fresen. Med 10 % sideforflytning blir den 1,67 ganger så høy. Dialogen viser hva den blir.
- **Minste radius** er hvor krapt banen svinger før hjørnene tas til slutt. **fra verktøyet** er halve diameteren på fresen. En større radius er snillere, men lar mer stå igjen til hjørnene.
- **Løft** og **mating på vei tilbake** gjelder bevegelsene mellom kuttene.
- **Vei ned:** fra en åpen side når det finnes en, ellers i spiral, eller i et hull som er der. I et hull går fresen ned med mating.

**Hjørner og mating** – alt her er av fra start
- **Matingen følger sponen i små trinn** setter matingen ned litt etter litt i stedet for i tre trinn. Programmet blir lengre.
- **Kutt begge veier fra en åpen side** kutter annethvert lag på vei tilbake. De kuttene er motfres, og kan ha sin egen mating.
- **Sirkler i smale slisser** åpner en sliss som er mindre enn dobbelt så bred som fresen, i sirkler langs midten.
- **Lengste vei tilbake nede:** er veien til neste kutt lengre enn dette, går fresen opp og over i stedet.
- Holderen, veien ned og **I kuttet** er som i [Grovfresing](#grovfresing).

Simuleringen skriver hvor mange grader av fresen som er i materialet langs en rett vegg, og det meste i hjørner og trange svinger. Der er matingen satt ned, og banen er oransje. I et skarpt hjørne som er like trangt som fresen, blir det omtrent 90° uansett. Steder som er smalere enn 1,1 ganger fresen, blir stående, og programmet sier fra. Det gjelder også en trang passasje mellom to rom. Da tømmes hvert rom for seg.

Kuttdata for dynamisk fresing er høyere enn for vanlig fresing. NordCAM foreslår farten til fresen uten å øke den, så bruk tallene fra leverandøren.

### Frese direkte på modellen

Velg **Område: Direkte på modellen** i **Grov (fres)** eller **Dynamisk (fres)**, og marker modellen. Da trenger du ikke tegne noe. NordCAM finner hvor fresen kan være i hver høyde, og hva som fortsatt står der av emnet.

1. **Dypt først.** Fresen går så dypt som **Dybde per kutt, største** tillater, men aldri dypere enn skjærene er lange.
2. **Så opp igjen**, til hvert vannrett sted mellom de dype kuttene, og i **trinn der flatene heller**. Et lite trinn lar mindre stå igjen til finfresingen. Med 0 blir det ingen trinn.
3. **Ett sted om gangen.** En lomme blir ferdig i alle høydene før fresen flytter seg til den neste.

- **Bare en del av modellen:** marker noen av flatene. Fresen går klar av resten av modellen også.
- **Boks inn:** marker lukket geometri, eller kanter på modellen, sammen med modellen. Fresen holder seg innenfor, går med senter på formen, eller går forbi den med radien sin.
- **Høyder:** alle, eller mellom to som du skriver.
- **Restfresing** trenger ingen innstilling. Bare det som fortsatt står igjen, blir frest, så legg en mindre fres etter en større og bruk de samme valgene. **Mer enn** bestemmer hvor mye som må stå igjen før det er verdt å frese. Tynne lag på veggene ser ikke simuleringen, se [Grovfresing](#grovfresing).
- **Koordinatplan:** automatisk finner retningen som ser mest, og du kan [låse den til et plan](#låse-til-et-koordinatplan). En flate på siden av en flens kan freses fra fronten på denne måten, med siden av fresen.
- Emnet er det som står igjen etter operasjonene foran. Trykk **Redo** når du har endret dem.

C-aksen må være låst. Holderen sjekkes mot emnet i simuleringen, men ikke mot den ferdige delen.

### 3D-fresing på modell

**3D (fres)** følger flatene på en modell med en kulefres, en fres med hjørneradius eller en annen fres som skjærer med enden. Den er laget for finfresing, så grovfres først.

1. Legg en fres og **3D (fres)** på prosesslisten.
2. Klikk på flatene som skal freses, eller klikk tre ganger for å ta hele modellen. Uten noe valgt tar NordCAM den ferdige delen, eller den eneste modellen som finnes.
3. Trykk **Do It**.

Fresen hviler på hele modellen overalt, også når bare noen flater er valgt. Derfor skjærer den ikke inn i resten. Den stopper der de valgte flatene slutter.

- **Metode:** nivåer der det er bratt og mønster på resten, mønster over alt, eller nivåer over alt. **Bratt fra** bestemmer hvor nivåene tar over. **Overlapp** skjuler skillet mellom dem.
- **Mønster:** rader frem og tilbake eller én vei, i valgfri vinkel, eller ringer fra midten eller fra utsiden.
- **Høyde på ryggene** setter sideforflytningen og høyden mellom nivåene ut fra radien på fresen. Skriver du sideforflytningen selv, viser feltet hvor høye ryggene blir. På en helling på 45° er de opptil dobbelt så høye.
- **Bare en del av flatene:** mellom to høyder, eller mellom to hellinger, for eksempel 0 til 5° for det som er vannrett.
- **Ramme rundt arbeidet:** velg lukket geometri, eller kanter på modellen, sammen med modellen eller flatene. Fresen holder seg innenfor, går med senter på formen, eller går forbi den med radien sin. En form inne i en annen blir ikke frest.
- **Bare der det står igjen emne** freser stedene der emnet står høyere over flaten enn grensen du skriver. Emnet er slik det står etter operasjonene før denne, så en liten fres går bare der en større ikke kom til.
- **Koordinatplan:** automatisk finner retningen som ser mest av de valgte flatene, i fronten eller fra siden i en vinkel. Du kan også [låse den til et plan](#låse-til-et-koordinatplan). Med automatisk bestemmer en ramme retningen.
- **Inngang og utgang** er buer som tangerer flaten.

Kutt som bare går i luft, blir ikke med. Programmet varsler når emnet står mer enn halve radien til fresen over flaten.

B og C står stille mens fresen skjærer, så flater som heller innunder seg selv, blir ikke frest. Banen består av korte linjer, og ligger innenfor 0,01 mm fra trekantene modellen deles opp i. **Toleranse for kurver fra modeller** i dokumentet bestemmer hvor nær trekantene ligger modellen. Holderen sjekkes mot emnet i simuleringen, men ikke mot den ferdige delen. Simuler, og se på holderen i dype steder.

Åpner du en operasjon igjen, blir flatene og geometrien valgt på nytt. Er rammen laget av kanter, huskes den til du velger noe annet. Endrer du modellen så den får et annet antall flater, ber programmet deg velge flatene på nytt.

### Gjengefresing

**Gjenge (fres)** freser gjenger i hull og rundt tapper, med en gjengefres som har én tann eller flere tannrader.

1. Legg en gjengefres og **Gjenge (fres)** på prosesslisten. NordCAM foreslår en standardgjenge som passer til fresen.
2. Velg innvendig eller utvendig, høyre eller venstre, og en standardgjenge eller egne mål.
3. Hent stedene under **Steder**, som for hull. Et hull på 8,5 mm gir M10 når fresen har stigning 1,5. Uten noe markert går en utvendig gjenge rundt senterlinjen.
4. Velg lengde og kutt, og trykk **Do It**.

- **Diameteren** er hullet for innvendige gjenger og ytterdiameteren for utvendige, som i dreiing. **Beregn** finner gjengedybden der flankene til den valgte fresen havner riktig. Teksten under viser hvor langt tennene når.
- **Bane:** fra bunnen og opp, eller fra overflaten og ned. Teksten viser om det blir medfresing eller motfresing.
- **Lengden** er til siste hele gjenge, eller til spissen av verktøyet. Velg spissen når hullet har bunn.
- **Antall kutt** deler gjengedybden, med like mye spon eller samme dybde i hvert kutt. **Nullkutt** er ekstra runder på ferdig mål.
- En fres med flere tannrader tar hele lengden på én runde. Er gjengen lengre enn tannradene, deles den i flere høyder, og hver høyde får sine egne nullkutt.
- Fresen går inn og ut på en bue som følger stigningen. Innvendig er matingen satt ned for senteret av fresen.
- **Radiuskorreksjon** skriver G41 eller G42, så du kan stille inn gjengen i verktøytabellen. Se [Senter eller kant av fresen](#senter-eller-kant-av-fresen).

En gjengefres lager sporet litt bredere enn sin egen tann, fordi den står rett mens gjengen stiger. Dialogen viser hvor mye, og programmet varsler når det blir mye. Grensen er anslått, så bruk tolk.

### Fresing mens C-aksen dreier

I **Kontur (fres)**, **Grovfres** og **Dynamisk (fres)** velger du under **Rotasjon** om C-aksen er **Låst under kuttet** eller **Dreier under kuttet**. Låst er stivest og gir rette vegger, så velg det når Y rekker.

- **I fronten** (G12.1) går X og C sammen, og formen blir den samme som med låst C-akse. Bruk det til former som er større enn Y rekker. Nær senter må C-aksen dreie svært fort, og programmet varsler når den må over 20 omdreininger i minuttet. Grensen er anslått.
- **Fra siden** (G7.1) tegnes formen flatt og rulles rundt delen: 10 mm på tvers blir 10 mm rundt overflaten. Bruk det til spor, gravering og lommer som følger omkretsen. En linje kan gå flere ganger rundt.
- **Fra en modell:** marker bunnen i en lomme som følger sylinderen, eller kantene på en slik flate. NordCAM ruller dem ut selv, og C-aksen dreier alltid for slike former.
- **Radien** formen rulles rundt, er der den ligger: koordinatsystemet, flaten på modellen, eller overflaten av emnet når den er tegnet gjennom senterlinjen.
- Fra siden peker veggene mot senter. Et spor får bare rette vegger når fresen er like bred som sporet. Bunnen i fresen er flat, så det står igjen litt mellom kuttene i en lomme. En mindre sideflytting gir en rundere bunn.
- **Rotasjon** gjentar arbeidet på flere vinkler, som ellers. C-aksen kan ikke dreie i kuttet med vippet hode.

Ingenting av dette er prøvd på maskinen. G12.1 er et tilleggsvalg i styringen. Har maskinen det ikke, kan posten skrive korte linjer i stedet, se [C-aksen dreier i kuttet](postprosessor.md#c-aksen-dreier-i-kuttet).

### Verktøysjekk

Alle freseprosessene har **Verktøysjekk** under **Fart og kjøling**. Med **Sjekk om verktøyet er brukket etterpå** måles verktøyet i måleføleren på maskinen, og maskinen stopper med alarm når det avviker for mye.

- **Største avvik (E)** er hvor mye verktøyet kan avvike. Nye prosesser starter med tallet i [MDD](#maskindefinisjon-mdd), 0,5 mm fra start.
- Bruker flere operasjoner etter hverandre samme verktøy, kommer sjekken én gang, etter den siste av dem. Det holder å krysse av i én. Har flere av dem hvert sitt avvik, brukes det minste.
- Kommer verktøyet tilbake etter et annet, sjekkes det på nytt der operasjonene har haken.
- Verktøyet kjører hjem med fresespindelen og kjølingen av og B på 0, blir målt, og kjører hjem igjen før verktøybyttet.
- Sjekken vises ikke i simuleringen, og er ikke med i **Total tid**.

Linjene og det styringen gjør med E, står i [postprosessor.md](postprosessor.md#verktøysjekk). E virker bare når bit 1 i parameter K281 er 1 på maskinen. Tørrkjør første gang.

### Låse til et koordinatplan

Alle de seks freseprosessene har **Koordinatplan** rett under **Spindel**. Det bestemmer hvor verktøyet kommer fra:

- **Automatisk, fra det markerte:** rett på geometrien eller flatene du markerer.
- **Et koordinatsystem ved navn**, for eksempel **Main XY**: langs dybdeaksen i det koordinatsystemet. B og C står bak navnet.
- **Egen vinkel på siden (B90):** fra siden, i vinkelen på C-aksen som du skriver inn.
- **Egen vinkel, vippet:** med hodet vippet, i B og C som du skriver inn.

**En flate på siden av en flens fra fronten:** velg **Main XY** i **Grov (fres)** eller **Dynamisk (fres)**, klikk flaten og trykk **Do It**. Flater som står på planet, freses direkte på modellen med siden av fresen, og programmet sier fra om det. **Kontur (fres)** følger linjen ved foten av flaten i stedet.

- Låsen følger koordinatsystemet. Dreier du det eller gir det et nytt navn, følger operasjonene som er låst til det, med.
- **Flere prosesser på en gang:** marker dem i prosesslisten, høyreklikk og velg **Lås til koordinatplan**. Prosesser på den andre spindelen har egne koordinatsystemer, så de blir stående som de var, og statuslinjen sier hvor mange.
- Geometri som ikke ligger i planet, blir avvist, og meldingen sier hvorfor. Ingenting dreies eller flyttes uten at du får vite det.
- C-aksen kan fortsatt dreie i kuttet når planet er fronten eller siden.
- En operasjon blir rød og sier hvorfor når hullene eller formen ikke lenger ligger i planet. Det skjer når du dreier koordinatsystemet bort fra hull som er valgt på en modell.

**Hull (fres)** og **Gjenge (fres)** låses på samme måte, uansett arbeid: bore og senterbore, sponbryting, hakkeboring, gjengetapp, brotsj, fresing i spiral og gjengefresing.

- **Fra det markerte** tar bare hullene som går langs planet.
- Steder du skriver inn, får C-vinkelen til planet. Fra siden kan du også skrive den motsatte vinkelen, for det er samme plan fra andre siden. Andre vinkler blir avvist. Bruk fanen **Rotasjon** til å gjenta hullene i flere vinkler.
- Steder du skriver inn, følger med når koordinatsystemet dreies. Steder som er valgt på en modell, blir stående der modellen har dem.
- Låser du en prosess som har steder i et annet plan, blir de stedene utelatt. Dialogen sier hvor mange, og de kommer tilbake hvis du bytter tilbake før du lukker den.
- **Hull** i dreiing har ingen lås. Den borer alltid i senterlinjen til spindelen.

### Skrått plan med B-aksen

Skrå flater, lommer, konturer, hull og gjenger freses med hodet vippet mellom fronten og siden. C-aksen står låst.

- Marker en skrå flate eller kantene på en modell, eller geometri i et skrått koordinatsystem. NordCAM finner B og C selv.
- **Hull (fres)** og **Gjenge (fres)** har **Verktøyet kommer: Skrått** og **Vipping fra fronten (B)**. **Fra det markerte** finner skrå hull i modellen og fyller inn vippingen, stedene og overflaten.
- Nullpunktet blir stående der det er. X i planet peker utover og bakover, Y til siden, og Z ut langs verktøyet.
- **Rotasjon** gjentar arbeidet på flere vinkler av C-aksen, som ellers.
- Med **Formen ligger: Automatisk** måles dybden fra det høyeste stedet på emnet over formen.
- Vippingen er mellom 0 og 90°. Flater og hull som vender bort fra fronten, må tas fra den andre spindelen.

I Mazak-programmet står B-vinkelen og G68 med den samme vinkelen. På andre spindel er den 180° minus vippingen, med en G68 til som i fronten. Inn fra hjemposisjon går X, Y og Z samtidig, fordi hver bevegelse i planet flytter både X og Z på maskinen. Simuleringen sjekker verktøy og holder mot emnet og chucken, men ikke selve fresehodet. Med vippet hode er det nærmere delen, så se ekstra nøye på det i tørrkjøringen.

Etter fresing vises emnet i simuleringen slik det virkelig er, også hvis det dreies videre. Firkantemner vises firkantet.

### Deaktivere en operasjon

Høyreklikk på en operasjon og velg **Deaktiver**, for å prøve programmet uten den eller ta vare på en variant du ikke bruker nå. Er flere valgt, gjelder det alle. **Ctrl+Shift+D** gjør det samme, og slår dem på igjen neste gang.

- Operasjonen blir liggende på plassen sin med alt den har, men er grå og overstrøket. Den regnes ikke ut, vises ikke i simuleringen, er ikke med i NC-programmet eller i jobbrapporten, og teller ikke i **Total tid**.
- De neste operasjonene regnes ut som om den ikke fantes. Er en grovoperasjon deaktivert, møter sletteverktøyet hele emnet, så se etter røde advarsler.
- **Post** viser hvilke operasjoner som er deaktivert og ikke kommer med i programmet.
- **Aktiver** slår den på igjen, og **Aktiver alle** tar alle på én gang. **Redo** på en deaktivert operasjon endrer den, men slår den ikke på.
- Valget lagres i delen og kan angres.

### Operasjonsliste og prosessliste

**Operasjonsliste** og **Prosessliste** har fart og mating med enhet, som i jobbrapporten: mm/omdr for dreiing og boring, mm/min for fresing. Kuttdybden er tom der prosessen ikke bruker den, og matingen er tom for gjenger. **Verktøyliste** har målene på verktøyene.

### Simulere én operasjon, og stoppe underveis

- **Simuler** i simuleringen har alle operasjonene i en liste. Velg én, og emnet tegnes slik det er når den starter. Glidebryteren og knappene holder seg da innenfor den operasjonen. Velg **Alle operasjoner** for å gå tilbake.
- Knappen **M1** er valgfri stopp. Pilen ved siden av har en liste der du krysser av operasjonene simuleringen skal stoppe før. Du kan også stoppe ved hvert verktøyskift, og før hver operasjon med rød advarsel. Trykk på spill av for å fortsette. Er knappen ikke trykket inn, stopper den ikke.
- Strekene over glidebryteren viser hvor operasjonene starter. De røde er stopp.
- Høyreklikk på en operasjon for **Simuler bare denne operasjonen**, **Simuler fram til denne operasjonen** og **Valgfri stopp i simuleringen før denne**.
- Stoppene lagres i delen og endrer ikke NC-programmet. Valgfri stopp i programmet (M1) står i **Operasjonsdata**.

### Skjermkortet, og hvor hardt PC-en jobber

- Emnet i simuleringen regnes ut på CPU-en i bakgrunnen, på flere kjerner. Bare det verktøyet har rørt siden forrige bilde, regnes på nytt. Rekker ikke PC-en alle bildene, hopper simuleringen over noen, og farten blir den samme.
- Skjermkortet tegner. Har PC-en to skjermkort, der det ene er fra NVIDIA, bruker NordCAM det raskeste. Da roterer bildet jevnere i et stort vindu, men det bruker mer strøm. På Linux slår du det av med **Tegn med NVIDIA-kortet** under **Fil → Innstillinger…**, og det gjelder fra neste gang NordCAM startes. På Windows velger du kort for programmet i skjerminnstillingene.
- **Hjelp → Om** viser hvilket skjermkort som tegner nå. Står det *llvmpipe* der, tegner CPU-en, og da mangler en driver.

### Hente tall fra modellen

Stå i et tallfelt, hold **Alt** og klikk på et punkt, en kant eller en flate. Tallet fylles inn, og musa viser det på forhånd. Hva det blir, følger feltet: et diameterfelt får diameteren, Z får Z sett fra spindelen operasjonen er på, en lengde får lengden på kanten eller flaten (eller dybden fra Z0), en radius får radien og en vinkel får vinkelen mot senterlinjen. Det virker på modeller og geometri i arbeidsområdet.

Noen skrivebord på Linux bruker Alt + klikk til å flytte vinduer. Høyreklikk da i tallfeltet, velg **Hent fra modellen …** og klikk uten Alt.

### Minste hull og levetid

- **Minste hull** i verktøyet er den minste diameteren en borestang kan jobbe i. NordCAM regner den ut fra stangen, uten klaring. Skriv inn Dmin fra katalogen for å bruke den i stedet. Er hullet mindre, blir operasjonen rød.
- **Levetid for en egg** er minutter i kutt. Med den viser **Verktøyliste** og jobbrapporten hvor mange deler en egg rekker til. Tiden i kutt er uten ilgang.

Bruker to operasjoner forskjellige verktøy med samme nummer og suffiks, sier operasjonen fra. Samme verktøy i to B-vinkler er i orden: det kjører hjem mellom dem, og hodet dreies der.

### Skjæredata i verktøyet

Uten egne tall er farten og matingen som foreslås, et forsiktig anslag for materialet. Har du bedre tall, kan verktøyet huske dem for hvert materiale:

1. Skriv inn farten og matingen i prosessen, og trykk **Ta vare på…** ved siden av **Foreslå for**.
2. Velg om tallene bare gjelder denne prosessen, eller alle prosesser med verktøyet. Tall for alle tar plassen til en egen rad for denne prosessen. Hak av for **Prøvd på maskinen** når de er det, og skriv gjerne en merknad, for eksempel skjæret du brukte.

Nye prosesser med det samme verktøyet i det samme materialet får disse tallene. Knappen i prosessen heter da **Bruk tallene i verktøyet**. Hold musa over den for å se hvor tallene kommer fra, og om de er prøvd. Det som er laget fra før, endres ikke.

- **Skjæredata** i verktøydialogen viser alle radene, også de fra leverandøren som du skriver inn selv. En rad kan gjelde ett materiale eller alle, og én prosess eller alle. Passer flere rader, vinner den som sier mest, og materialet teller mer enn prosessen.
- Dybden og sideforflytningen til kuttet lagres bare for å huskes. De settes ikke inn i prosessen.
- Kuttet står som «5 mm dypt × 3 mm sideveis», og feltene heter **Skjæredybde (ap)** og **Sideveis (ae)**. Under feltene står turtallet, og for freser og bor matingen i minuttet. For dreieskjær er det et eksempel på én diameter. Når maskinen ikke går så fort, står det at turtallet er holdt på grensen.
- Er farten i verktøyet for alle materialer, og mer enn dobbelt så høy som anslaget for materialet i delen, sier prosessen fra.
- Et bor får samme skjærehastighet og mating i hovedspindelen som i fresespindelen.
- Et fast turtall i dreiing har ingen skjærehastighet å ta vare på. Slå på konstant skjærehastighet først. Kommer diameteren på en gjenge fra formen, må formen være valgt.
- Blir verktøyet en annen type, for eksempel en fres i stedet for et bor, blir radene borte. De kommer igjen når du går tilbake før du lukker dialogen.
- Lagre verktøyet i biblioteket for å ha tallene i andre deler. Ligger det der fra før, blir radene der byttet med de nye. Den andre veien, når verktøyet finnes i delen fra før, får det bare radene det mangler. Radene som er der, endres ikke.

### Sammenligne med den ferdige delen

Knappen **Sammenlign med ferdig del** i simuleringen farger emnet: grått er ferdig (innenfor 0,02 mm), blått til lilla er materiale som står igjen, og rødt er kuttet for mye. Under står det mest og hvor det er. Hold musa på kanten av emnet for å lese av tallet der. Trykk på stedet der det er mest igjen, eller der det er kuttet dypest, så flyttes bildet dit og viser tallet. Gjenger er ikke med, og det bak delen regnes ikke.

### Prosessgrupper

En gruppe er en liste prosesser med verktøy og innstillinger. Fyll prosesslisten, dobbeltklikk på en tom plass og velg **Lagre prosesslisten som gruppe…**. Gruppen ligger siden under typene i det samme vinduet, i alle deler. Verktøy som mangler, blir lagt til. Høyreklikk på en gruppe for å erstatte, gi nytt navn eller slette. **Mappe…** velger hvor gruppene ligger.

### Egne startverdier

Bruker du alltid de samme innstillingene i for eksempel grovdreiing, kan nye prosesser starte med dem. Sett opp én prosess slik du vil ha den, høyreklikk på den i prosesslisten, og velg **Bruk disse innstillingene for nye prosesser**. Hver type prosess har sine egne. I dreiing er det også egne for utvendig og innvendig, og for endeflate når det er spor.

- Med er arbeidsmåten: blant annet sletmonn, tilbaketrekk, slettekutt, hakking, fas eller radius på hjørnene, sponbryting, inn- og utkjøring (men ikke egne punkter), kjøling og klaring. I grovdreiing er også kuttdybden med. I gjengefresing følger retningen gjengen, og den er ikke med.
- Verktøyet, grensene, stedene, hulldybden, farten og matingen er ikke med. De følger delen, verktøyet og materialet. Tallene for fart og mating kan du ta vare på i verktøyet, se [Skjæredata i verktøyet](#skjæredata-i-verktøyet).
- Er klaringen den samme som i dokumentet, følger nye prosesser klaringen i dokumentet i hver del.
- Overskriften sier «med dine startverdier» når en ny prosess bruker dem. Prosesser og operasjoner som finnes fra før, endres ikke.
- **Tilbake til NordCAMs verdier** ligger på det samme stedet i menyen.

Startverdiene ligger i `own-start.ncamstart` i samme mappe som prosessgruppene. Sletter du filen, er NordCAMs verdier tilbake for alle.

### Bibliotek

**Bibliotek** har to faner, **Verktøy** og **Operasjoner**. Velg det du vil ta vare på i listene, og lagre det i en fil.

- Verktøyene står etter nummer, med en svak hake på dem som alt er i delen. Søket finner navn, nummer, type og holder.
- Et verktøy legges i delen med dobbeltklikk. Er det der fra før, brukes det som finnes.
- Er nummeret alt brukt av et annet verktøy i delen, får det nye det neste ledige. Statuslinjen sier fra, og det står i ballongen på flisen til du har åpnet verktøyet. Sjekk nummeret mot magasinet. Det gjelder også verktøy som følger med operasjoner, prosesser og prosessgrupper.
- Operasjoner lagres med verktøyene og formene sine. De kan legges sist i operasjonslisten, eller i prosesslisten til bruk på en annen form.
- Filene heter `.ncamtools` og `.ncamops`. **Mappe…** velger hvor de ligger. Velg en nettverksdisk når flere PC-er skal ha det samme biblioteket, eller bruk **Mer → Lag en kopi å dele…**

### Gule og røde merker

| Merke på operasjonen | Betyr |
|---|---|
| Rød trekant | Noe er galt. Ved kollisjon eller for høyt turtall spør posten før den skriver programmet. Kan banen ikke lages, blir det ikke noe program før operasjonen er rettet eller slått av. |
| Gul trekant | Noe du bør se på, men som ikke stopper programmet |
| **Utdatert** | Banen er gammel. Trykk F5, se [Mens operasjonene regnes](#mens-operasjonene-regnes). |

Hold musen over operasjonen for å lese teksten. Har den en verktøybane, står teksten også under glidebryteren i **Simulering**. **Post** viser en liste over alle merkene før du lager programmet, med de røde først, og hva som ikke er kontrollert: verktøy uten holdermål, chuck som er slått av, og egen G-kode.

**Finne stedet:** Den røde teksten under glidebryteren i **Simulering** har **Vis**, som går til bevegelsen der det skjer. Er det flere slike steder i programmet, går **Forrige** og **Neste** fra den ene til den andre. De røde trekantene på glidebryteren er stedene. **Vis problemet i simuleringen** ligger også på høyreklikk på operasjonen. Hver type feil vises der den skjer første gang i operasjonen. Fresing i den ferdige delen vises der den er dypest. En feil som gjelder hele operasjonen, for eksempel for høyt turtall, har ikke noe sted og derfor ikke **Vis**. **Post** har listen over alt.

Programmet merker også tall som ser ut som skrivefeil i dreiing og boring: mating over 0,8 ganger neseradien (aldri over 1,2 mm), over 10 % av diameteren til boret eller over 15 % av bredden på stikkskjæret, og skjæredybde over to tredeler av skjærlengden i Grov. Grensene er anslag.

### Når modellen eller formen er endret

Operasjoner som er laget fra en modell eller fra geometri, følger med når den endres, men ikke alltid helt:

- **Fresing** husker flatene, kantene og hullene som ble valgt på modellen. Er en av dem endret, flyttet eller borte, får operasjonen gult merke. Velg på nytt, og trykk **Redo**. Det gjelder også når modellen er byttet med **Erstatt** eller slettet. Er det bare noe annet på modellen som er endret, skjer det ingenting. Er flere former valgt i samme **Do It**, får alle operasjonene derfra merket når en av dem er endret.
- **Hull** står i tabellen i prosessen. Åpne operasjonen, marker hullene, trykk **Fra det markerte**, og så **Redo**.
- **3D (fres)** og grovfresing rett på modellen følger flatene når hele modellen flyttes. Finnes ikke flatene igjen, eller er modellen slettet, blir disse operasjonene røde og får ingen verktøybane før du har valgt på nytt.
- **Dreiing** får gult merke når start- eller sluttmarkøren ikke lenger ligger på formen. Da starter eller slutter kuttet på det nærmeste stedet. Det gjelder også når formen er borte, eller når modellen er slettet eller flyttet bort fra Z0. Da står den gamle banen. Se hvor markørene står, og trykk **Redo**.

Operasjoner fra eldre filer husker ikke hva de ble laget fra, så fresing i dem får ikke merket før du har valgt formen og trykket **Redo**. For hull må du først ta dem **Fra det markerte**.

### Tall og taster i simuleringen

Under glidebryteren står hvor verktøyet er, med samme fortegn og tall som i NC-programmet: X (diameteren i dreiing), Y, Z og C, matingen, turtallet og koden for bevegelsen. Det er det programmerte punktet, ikke stedet der skjæret berører emnet. Ved fresing er det i planet til operasjonen. Til høyre står hvor mye av tiden som har gått, og hvor lang tid hele programmet tar. Simuleres bare én operasjon, er det tiden for den, uten verktøybyttet. Tiden er et anslag.

Noen tall er ikke som i programmet:

- Syklusene i maskinen, for boring, gjengetapper og gjenging, vises som bevegelsene de gjør. Matingen til en gjengetapp står i mm/min.
- Når C-aksen dreier i kuttet, er X avstanden fra senterlinjen og C vinkelen fra 0 til 360°. Med G12.1 har programmet X og C i millimeter, og med G7.1 kan C gå forbi 360°.
- C-aksen på motspindelen heter C her og U i programmet til Mazak.

| Tast | Hva den gjør |
|---|---|
| Mellomrom | Spill av og stopp |
| → og ← | Én bevegelse fram eller tilbake |
| Page Down og Page Up | Til slutten av denne operasjonen, eller tilbake til starten på den og så til den forrige |
| Home og End | Til starten eller slutten |
| + og − | Raskere eller saktere |

Tastene virker når **Simulering** er åpen, men ikke i et felt, i en nedtrekksliste eller i en annen palett med felter. Listene på sidene ruller med Page Up og Page Down.

### Hvor langt verktøyet må stikke ut

For freser og bor regner programmet ut hvor langt verktøyet må stikke ut av holderen i hver operasjon, ut fra emnet slik det er når verktøyet kommer til det. Holderen får 1 mm luft.

- Treffer holderen emnet, sier teksten hvor mye lenger ut verktøyet må stikke.
- Kan en fres være kortere, sier **Simulering** hvor langt som er nok. Et kortere verktøy er stivere.
- Jobbrapporten har begge lengdene, for alle operasjonene verktøyet brukes i.
- Gjøres arbeidet på flere plasser rundt delen, er det den plassen som trenger mest, som teller.
- Er det skaftet som treffer, hjelper det ikke å la verktøyet stikke lenger ut. Da trengs lengre skjær eller en hals, og det sier teksten.

Lengden på en fres er aldri kortere enn skjærene og halsen. Hvor lange sporene på et bor er, vet ikke programmet, og holderen må ikke gripe på dem, så det må du se på selv. Fresehodet, chucken og bakkene er ikke med, så se på dem før du korter inn et verktøy. Lengden regnes ikke ut for verktøy uten holdermål, eller når en form freses rundt sylinderen mens C-aksen dreier.

### Fresing og boring mot den ferdige delen

Er den ferdige delen en modell, blir en operasjon rød når fresen eller boret tar noe av den, og teksten sier hvor dypt.

- Grensen er 0,1 mm, og 0,15 mm når en form freses rundt sylinderen mens C-aksen dreier. For bor over 14 mm er den 0,7 % av diameteren, for et hull til en gjenge er ofte tegnet litt trangere enn boret til det.
- Bunnen av et hull er ofte tegnet flat, så spissen på boret og innløpet på brotsjen får gå dypere.
- En fas, en avrunding eller et senterhull som ikke er tegnet, eller som er tegnet mindre, gir gult merke. Skal operasjonen kutte noe annet som ikke er tegnet, krysser du av for **Det er meningen at den skjærer i den ferdige delen** i **Operasjonsdata…**.
- Gjenger og gjengetapper kontrolleres ikke, for de er sjelden tegnet slik de blir skåret.
- Etter en overføring kontrolleres delen mot den samme modellen, så lenge den andre spindelen ikke har eget emne.
- En grov STL-fil har flater i de runde hullene, og da kan et hull som er riktig, bli meldt. Bruk en STEP-fil eller et finere nett.

### Jobbrapport

**Rapport** (også **Fil → Jobbrapport…**) har felter for kunde, ordre, tegning, revisjon, antall, dato, oppspenning og merknader. Resten kommer fra delen: emnet med omtrentlig vekt, chuck og bakker for hver spindel med det største turtallet, verktøyene som brukes, operasjonene, tidene, og hvilket NC-program som sist ble laget fra delen. Den kan skrives ut, eller lagres som PDF eller nettside. Det du fyller inn, lagres i delen. Er datoen tom, får rapporten dagens dato.

- **Oppspenning:** nullpunktet, for eksempel «G54, Z0 = ferdig front», og hvor langt emnet stikker ut av bakkene på hver spindel som har chuck. Det er også tid for hele antallet når **Antall** er et helt tall over 1.
- **Verktøyene** har ikon, skjærkode når verktøyet har et annet navn, stigning og form for gjengeskjær, bredde og største dybde for stikkstål, første stikk i planstikking, og hvilket hjørne som er målt. I holderkolonnen står B-vinkelen og spindelretningen. Hvor langt verktøyet stikker ut av holderen, og hvor langt holderen stikker ut av festet, står hver for seg.
- **Bilde av arbeidsområdet** tas slik delen er snudd, med plass til hele delen, så roter den først. Visningen din er den samme etterpå.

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
- **Chuck og bakker** i dokumentet har én side for hver spindel: hvilken chuck som står på, typen bakker (myke, harde, høye, segment eller egne mål), radien på den ytre enden av bakkene, hvor langt emnet går inn, og om hver bakke skal plasseres for seg. Bakkene er runde der de ligger mot emnet. Bildet følger tallene, og har målene på grepet, spenndiameteren og hvor langt emnet stikker ut, også som antall ganger diameteren. Er chucken av, viser det bare emnet. **Nærmere senter** og **Lenger ut** flytter bakkene 1 mm for hvert trykk.
- **Tegn bakker…** åpner et vindu der du tegner egne bakker, se [Egne bakker](#egne-bakker).
- Med **Vis og kontroller chucken** på vises chucken hele tiden, gjennomsiktig utenfor simuleringen, og en operasjon blir rød når skjæret eller holderen treffer chuck eller bakker.
- **Største turtall** i **Chuck og bakker** er hvor fort dette emnet får gå i disse bakkene. Du bestemmer tallet selv, for NordCAM regner ikke ut hvor hardt bakkene holder. Går en operasjon fortere, blir den rød. Det laveste av dette, chucken og spindelen gjelder, se [Maskindefinisjon](#maskindefinisjon-mdd). Tallet for chucken er bare med når **Vis og kontroller chucken** er på. De to andre gjelder alltid.
- **Utility** overfører delen fra hovedspindel til motspindel, eller tilbake. Den trenger ikke noe verktøy. Hele delen følger med og er emnet på den andre spindelen. Operasjonene etterpå velger spindelen delen står i; feil spindel gir en feilmelding. **Foreslå fra chuckene** regner ut W-posisjonen fra målene i dokumentet og MDD.
- **Avstikk med delen i begge chuckene**: kryss av for **Hold begge chuckene lukket for et avstikk** i Utility, og sett et avstikk som neste operasjon på spindelen som gir fra seg delen. Spindlene roterer sammen mens det kutter, og motspindelen kjører hjem med delen etterpå. Avstikket må gå helt gjennom. Kodene er ikke prøvd på maskinen; se [postprosessor.md](postprosessor.md).
- **Visning → Bare én spindel** skjuler den andre spindelen, og **Kort avstand mellom spindlene** tegner dem nærmere hverandre. Begge endrer bare bildet.
- **Hjemposisjon** skrur egen X og egen Z på hver for seg. Av gir den vanlige hjemposisjonen til maskinen. Under feltene står linjene slik posten skriver dem. Er tallet større enn vandringen i maskindefinisjonen, kommer det en gul tekst. NordCAM vet ikke hvilken vei aksene teller, så kontroller fortegnet på maskinen.

### Egne bakker

**Dokument → Chuck og bakker → Tegn bakker…** åpner tegnevinduet. Bildet viser bakken fra siden og hele settet forfra, og følger tallene.

- Skriv lengde, bredde, høyde, diameteren på den indre enden, radius på den ytre enden og fas. **Bredde på den indre enden** og **Vinkel på de spisse sidene** gir en spiss bakke. Vinkelen kan bare brukes når den indre enden er smalere enn bakken.
- Tabellen har opptil åtte trinn, fra fronten og innover, med dybde, diameter, vinkel på veggen og hjørneradius. Trinnet som er valgt, holder emnet, og er blått i bildet. Du kan bytte trinn i dokumentet etterpå.
- Diameteren er den bakkene ble dreid ut til. Er emnet større eller mindre, flyttes bakkene ut eller inn, og de beholder den utdreide radien.
- **Lagre** og **Lagre som…** legger bakken i mappen `jaws` ved siden av programmet, som én fil av typen `.ncamjaw`. Kopier filen til samme mappe på en annen PC for å bruke den der. Er filen endret siden bakken ble hentet, spør NordCAM før den skriver over.
- Fire eksempler følger med: ett trinn, tre trinn, en bred bakke for tynne ringer og en spiss bakke med skrå vegg. Målene er bare eksempler.
- **Bruk i chucken** legger bakken inn i delen. Delen har sin egen kopi, så den kan åpnes på en PC uten filen, og den endres ikke når filen endres.
- Bakker som holder innvendig i emnet, kan ikke tegnes ennå.

### Geometri

- Tastene 1 til 9 følger knappene i geometripaletten. Enter lager elementet, Shift+Enter lager det og fortsetter, Esc går tilbake.
- Linjer og sirkler er hele til de kobles. **Koble / koble fra** trimmer dem der de møtes.
- **Geometry Expert** beskriver en form rad for rad. Den femte kolonnen heter **Vinkel** for en linje og **Radius** for det som er rundt, og den første raden heter **Start**. Er en rad ikke ferdig, blir ikke formen laget før du har fullført eller slettet den. En form som hentes inn og endres, blir liggende i koordinatsystemet sitt, med dybden sin.
- **Geometri fra solider** henter kanter, flater, punkter, hull, snitt, dreid omriss og omriss inn i gjeldende koordinatsystem.
- Koordinatsystemer lages fra en flate, fra tre punkter eller med tall. Viser delen X som diameter, skrives nullpunktet i X også som diameter. Minus er den andre siden av senterlinjen.
- Statuslinjen viser diameteren uten fortegn. Under senterlinjen står **(X-)** bak tallet.
- **Mål**: velg funksjonen, klikk på det som skal måles, og klikk der målet skal stå. Dra teksten for å flytte det. Slett med Delete eller ved å dra det til søppelet.
- **Flytt og drei** virker på modeller og geometri i alle akser, med eller uten kopier.

### Arbeidsgrupper, koordinater og modeller

- **Øyet** viser en arbeidsgruppe også når en annen er den gjeldende, og det blir stående slik du setter det. Den gjeldende vises alltid. Er øyet til den av, tegnes det svakere.
- **Kategorier**: velg **Ny kategori** i listen over arbeidsgrupper eller koordinater, og dra rader til den. Er en kategori valgt, havner nye der. Koordinater har **Main** og **Sub** fra start.
- Pilen ved **Arbeidsgrupper** og **Koordinater** øverst velger den gjeldende raskt.
- **Body bag** viser et bilde av hver modell. F2 gir modellen et navn. **Egenskaper…** på høyreklikk har navn, materiale, farge, kommentar, mål, volum, vekt, overflate og tyngdepunkt.

### Mus

Kuben i hjørnet sier **Front (Z+)**, **Bak (Z-)**, X+, X-, Y+ og Y- for dreiing, og Over, Under, Foran, Bak, Høyre og Venstre på en fresemaskin.

Venstre velger, dobbeltklikk tar det som hører sammen, Ctrl eller Shift + venstre legger til, midtknappen roterer, høyre (eller Ctrl + venstre, eller Shift + midtknappen) flytter bildet når du drar, og hjulet zoomer. Høyreklikk åpner menyen eller avslutter tegning.

## Maskindefinisjon (MDD)

**Dokument → Rediger MDD…** har spindlene, chuckene, kjølingen og verktøysjekken til maskinen.

**Spindler** er én eller to, med avstanden mellom spindelnesene når motspindelen står hjemme (1500 mm på i-450H S). Med én spindel er motspindelen og Utility borte fra valgene.

**Chucker** har 8", 10", 12" og 15" fra start. Kryss av for spindlene hver chuck kan stå på; bare de kan velges i dokumentet. Målene er typiske, så rett dem etter dine egne. **Største o/min** er det som står på chucken. Høyden er fra spindelnesen til fronten av chucken, uten bakkene.

**Hovedspindel, høyst** og **Motspindel, høyst** i **Akser og spindel** er det største turtallet til dreiespindlene. **Ikke kjent** betyr at turtallet ikke kontrolleres. Tøm feltet for å ta bort en grense. En ny prosess starter ikke over grensen for spindelen den står på, og prosessdialogen viser hvilken grense som gjelder. Prosesser fra grupper og biblioteket beholder turtallet sitt, og blir røde når det er for høyt.

Med konstant skjærehastighet er det **Største turtall** i prosessen (G92) som sammenlignes, også når kuttet ikke kommer så høyt. Fresing sammenlignes med **Fresespindel, høyst**.

**Tid for et verktøyskift** brukes bare til den totale tiden. 10 s er anslått, så mål den på maskinen. Ilgangen er regnet som 20 m/min, også det anslått.

**Kjølevæske**: hver prosess velger fritt blant disse, også flere samtidig:

| Kjøling | Kode | Trykk |
|---|---|---|
| Høytrykkspumpe | M131 | M100 = 10 bar, så 10 bar mer per kode til M106 = 70 bar |
| Utvendig spyling | M8 | |
| Lavtrykk, innvendig spyling | M51 | |

M9 slår av alt. Navn, koder, trykktrinn og hva nye prosesser starter med, kan endres i tabellen. Endringene gjelder alle deler som bruker samme MDD. Er en kode eller et trykktrinn skrevet feil, blir ruten rød, og under tabellen står hva som er galt.

**Glatting** har kodene som får styringen til å jevne ut banen i fresing. Hver styring har sine egne, så de står her og ikke i posten. `#` er tallet som velges i operasjonen: `G61.1P#` og `G64` på Integrex. Andre eksempler er `G5.1Q1R#` og `G5.1Q0` på Fanuc, og `G187P#` og `G187` på Haas. Du skriver også det minste og største tallet, og hva nye prosesser starter med. Uten haken er ikke valget med i freseprosessene.

**Verktøysjekk** slår på [sjekken](#verktøysjekk) i freseprosessene, og har kodene for den: `M283` før, `G136B1J9M1Q52` for selve sjekken og `M284` etter. E skal ikke stå i koden, for den kommer fra operasjonen. **Største avvik (E)** er det nye prosesser starter med. En MDD for Integrex i-450H S fra en eldre versjon får dette av seg selv.

**Akser og spindel** har vandring, ilgang, det største turtallet til spindlene, verktøyholder og magasin. Ilgangen brukes bare til tiden. Turtallene og vandringen i Y brukes i kontrollene, og resten er foreløpig til å slå opp i.

### Legge til en maskin

1. Trykk **Dokument → Ny maskin…**.
2. Gi maskinen et navn, og velg hva den skal starte fra: Integrex i-450H S, dreiebenk med én spindel, 3-akset fres med Fanuc, eller en maskin du har fra før.
3. Rett målene i vinduet som åpnes. Maskinen lagres som en ny fil i mappen `mdd`, og velges for delen sammen med posten sin.

Dokumentet viser bare det maskinen har. På en fres er chuck og bakker, motspindel, hjemposisjon og dreieprosessene borte. Bytter du maskin på en del som har dreieoperasjoner, blir de merket røde.

Tallene for Fanuc-fresen er vanlige startverdier, ikke fra en bestemt maskin. Dreiebenken bruker posten til Integrex til du velger en annen, så den må tilpasses før bruk.

## Firkantemne

**Dokument → Arbeidsområde → Emne** er **Rundt** eller **Firkant**.

- Under bildet står hvor langt emnet skal kappes, og om lag hva det veier i materialet som er valgt.
- **I dreiing** ligger firkantemnet midt i spindelen. Dreiingen starter utenfor hjørnene, så 80 × 60 mm regnes som ⌀100. Simuleringen viser emnet firkantet.
- **I fresing** velger du hvor X0, Y0 og Z0 er på emnet. **Rundt den ferdige delen…** henter målene fra modellen og legger til det du vil ha på hver side.

## Senter eller kant av fresen

**Dokument → Innstillinger for bearbeiding** har valget for hele delen. Det gjelder radiuskorreksjon (G41 og G42) når **Radiuskorreksjon** er på i **Kontur (fres)** eller **Gjenge (fres)**. Hull bruker alltid banen til senteret.

- **Kanten av fresen**: programmet har selve formen, og verktøytabellen på maskinen skal ha hele radien.
- **Senteret av fresen**: programmet har banen til senteret, og verktøytabellen skal bare ha avviket.

NC-koden har en kommentar om hva som skal stå i tabellen. **Kontroller tabellen mot den før du kjører**, for feil verdi gir feil mål på hele radien.

### Flytte MDD til en annen PC

MDD er en vanlig fil i mappen `mdd` ved siden av programmet, for eksempel `mdd/mazak-integrex-i450hs.mdd`. Endringer i dialogen lagres i filen.

- Kopier filen til mappen `mdd` på den andre PC-en for å få samme maskin der. Er programmet åpent, start det på nytt.
- Har du flere maskiner, ta en kopi av filen med et nytt navn og velg den under **Dokument → Maskin (MDD)**. Delen husker hvilken MDD den bruker.
- Mangler filen når en del åpnes, sier programmet fra og bruker standarden for Integrex i-450H S.
- Ta med filene dine fra `mdd`, `jaws` og `posts` når du pakker ut en ny versjon.

## NC-programmet

**Post** foreslår filen programmet ble skrevet i forrige gang, eller navnet på delen i mappen til delen.

- **Rettelser for hånd:** NordCAM husker hva den skrev i hver fil. Er filen endret etter det, laget fra en annen del, eller er det en NordCAM ikke kjenner, spør den før den skriver: **Erstatt**, **Nytt navn…** eller **Avbryt**. Det gjelder også kopien i mappen til maskinen.
- **Tidligere programmer…** har programmet slik det var før hver gang NordCAM skrev noe annet i filen, og kan legge et av dem tilbake. De ti siste beholdes, og det siste fra hver av de ti siste dagene. De som er endret for hånd, og de NordCAM ikke har laget her, er merket og telles for seg. De fra mappen til maskinen er også med. Er bare datoen ny, kommer det ikke et nytt.
- **Gul prikk på Post:** Delen er endret siden programmet ble laget. Paletten sier hvilke operasjoner det gjelder. Det vises også i jobbrapporten. NordCAM lager programmet på nytt i bakgrunnen for å se etter, så også endringer i posten og verktøyene kommer med. En ny versjon av NordCAM kan også gi et annet program, og da står det.
- **Teksten** er alltid fra filen som står i **Programfil**. Velger du en annen fil, vises programmet som ligger der, eller ingenting når filen ikke finnes.
- **Merknadene:** Like merknader står på én linje, med de røde først: «Operasjon 2, 4-14: …». Klikk på et nummer, så går NordCAM til operasjonen, og til stedet på delen når det er et problem i banen. Det som ikke er kontrollert, står i gult.
- **Kopier også til mappen til maskinen** er grå til mappen er valgt under **Fil → Innstillinger**. Ballongen sier hvor kopien havner.
- **Valgte operasjoner** får en egen fil, for eksempel `AKSEL-OP3-5.EIA`, og programmet sier øverst at det bare har dem.
- Kommentaren foran hver operasjon har nummeret fra operasjonslisten.
- Øverst i programmet står filen til delen, revisjonen fra jobbrapporten, og når og med hvilken versjon av NordCAM det ble laget.
- Styringen har bare vanlige bokstaver. I kommentarene og i din egen G-kode blir Æ til AE, Ø til OE, Å til AA og ⌀ til D.

Den innebygde editoren leser filen på nytt når programmet lages igjen. Har du skrevet noe der som ikke er lagret, beholdes det, og den spør før den lagrer over det nye.

NordCAM vet bare om programmer den har laget på denne PC-en, og husker dem etter mappen til programmet og delen. Den spør derfor den første gangen du skriver over et program fra før denne versjonen, og når mappen til delen er flyttet.

## Postprosessor

Postene er vanlige tekstfiler i `posts/`. Hver blokk er en mal slik koden skal se ut, og en blokk kan i stedet være en Lua-funksjon når noe er mer komplisert. Alle funksjoner, verdier og koder er forklart i [postprosessor.md](postprosessor.md). Skriptet har ikke tilgang til filer eller systemet.

## Begrensninger

- Program i tommer, krysningspunktet og snudd kutteretning er ikke prøvd på maskinen. Tørrkjør dem først.
- I tommer skrives lengder og mating med opptil 5 desimaler.
- Står emnet høyere enn overflaten der du freser, for eksempel fordi fronten ikke er plandreid, starter arbeidet oppe ved emnet. Det gjelder **Hull**, **Kontur**, **Grov**, **Dynamisk** og **Gjenge (fres)**, og operasjonen sier fra. Den ekstra høyden fordeles på kuttene, og dybden måles fortsatt fra overflaten. Med **Egne dybder** beholdes dybdene, så det første kuttet blir dypere. En høyere vegg ved siden av kuttet teller ikke med. En gjenge freses ikke i det som står over overflaten.
- I dreiing går ilgangen rundt emne som står igjen. Finnes det ingen vei rundt, stopper den foran det og fortsetter med mating, og operasjonen sier fra. En vei du har valgt selv, blir ikke endret.
- Holderen kontrolleres i dreieplanet mot emnet slik det er i øyeblikket, med målene i verktøydialogen. Målene som fylles inn av seg selv, er typiske standardmål; sjekk dem mot holderen. Verktøy uten mål kontrolleres ikke, og det står da i simuleringen.
- Chuck og bakker kontrolleres mot skjæret og holderen når de er slått på i dokumentet, som om bakkene roterer. Målene på chuck og bakker er typiske; segmentbakkene er anslått. For dreieverktøy kontrolleres også den rette veien ut fra det første og det siste punktet, og veien videre til neste operasjon med samme verktøy. Resten av kjøringen til og fra verktøyskift kontrolleres ikke, og heller ikke fresehodet.
- Overføringen skjer med begge spindlene i ro. Overføringen, og avstikk med delen i begge chuckene, er ikke prøvd på maskinen. Turtallsgrensen i avstikket må passe for begge chuckene.
- Stikking er ikke prøvd på maskinen. Hvert lag i «lag for lag» og «drei sidelengs» har samme dybde, så på skrå vegger står det igjen trapper som finkjøringen tar. Undersnitt i spor støttes ikke.
- Venstregjenger, venstreholdere, gjengetapper og API-gjenger støttes ikke. En modell laget av et simulert emne får ikke med gjengesporene.
- Målene på gjengeskjær er typiske verdier. Sjekk dem mot esken til skjæret.
- I fresing kan det foreløpig lages hull, konturer, gjenger og grovfresing med rette vegger. Åpne sider ved kanten av emnet regnes ut fra emnet i dokumentet, ikke fra det tidligere operasjoner har tatt bort. 
- NC-koden for fresing er ikke prøvd på maskinen. **Kontroller særlig hvilken vei C-aksen dreier**, radiuskorreksjonen (G41 og G42), og at boresyklusene gjør det du venter. Syklusene er skrevet etter manualen.
- Dreide gjenger vises som riller når emnet også er frest, og hull som er gjenget med tapp, vises med full diameter uten gjenger. Fresede gjenger vises slik de blir. **Sammenlign** og emne til modell gjelder bare det som er dreid.
- Det er heller ikke flere deler i samme oppspenning eller verktøyskift via mellomposisjoner.
- Klaringsflater for Air og Rapid på geometri lagres og vises, men påvirker ikke verktøybanene.
- Deler som ikke er runde, dreies til formen de dekker når de roterer (hull og fresinger regnes som fylte der noe av snittet har materiale).
