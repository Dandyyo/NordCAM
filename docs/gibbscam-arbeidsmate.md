# Slik legger GibbsCAM operasjoner på geometri og modeller

Oppslag for videre arbeid med NordCAM. Teksten er skrevet med egne ord etter å ha lest begge dokumentene i sin helhet 30. desember 2026. Manualene selv skal ikke inn i git.

## Kilder

- **04 Getting Started** (72 sider): <https://www.scribd.com/document/951947820/04-Getting-Started>
- **05 Geometry Creation** (64 sider): <https://www.scribd.com/document/951947818/05-Geometry-Creation>
- 08 Turning, om markører, sirkler, inngang/utgang og prosessgrupper: <https://bu.edu/epic/files/2023/01/08_Turning.pdf>

## Arbeidsmåten, og hvor den finnes i NordCAM

| GibbsCAM | NordCAM |
|---|---|
| Dobbeltklikk på tom prosessflis, velg type, velg verktøy, og dialogen åpnes | Det samme: `newProcess` og `chooseTool` |
| Dra et verktøy til flisen og velg typen etterpå | Dra verktøyet, og dobbeltklikk på flisen |
| Dra flere verktøy samtidig, også inn mellom to fliser | Det samme. Slipp på streken mellom flisene: `droppedBetween`, `makeRoom` |
| ALT gir verktøyet eller funksjonen til alle valgte fliser | Det samme |
| Do It i arbeidsområdet, i prosessdialogen og på høyreklikk | Det samme |
| Alle prosessene i listen brukes på samme form, og operasjonene lenkes | `Operation::link` og `Operation::step` |
| Flere former gir flere operasjoner | Det samme. Ett verktøy tar alle formene før neste prosess |
| Markører for start og slutt på formen; høyreklikk plasserer dem | Dra dem, eller høyreklikk på geometrien eller modellen |
| Konturen slutter ved sluttpunktet | `stopAtMarker` i `turning.cpp` |
| Start- og sluttpunkt utenfor delen, på forlengelsen av linjen eller buen | `Markers`, `dragMarker`, `markedLine` og `markedMaterial` i `sketch.cpp`; `beyondA`/`beyondB` i operasjonen |
| Move Start/End Point to, med + og − | `moveMarker`, `MainWindow::askMarker` |
| Sirklene for siden av formen, og midt på | `Offset` i `viewer.hpp`, `MainWindow::chooseOffset`. Siden er innkjøringen (utvendig/innvendig); midt på er `Operation::onLine` |
| Entry/Exit med radius og linje, hver for seg | `Lead` og `leadPath` i `geometry.cpp`, `runAlong` i `turning.cpp` |
| Rough Type «Plunge»: Cut Width, Center Out Cuts, Multi-Pass, Peck Full Out, Peck Retract, On First Plunge Only, First Feed | `GrooveRough`, `stepover` og `peck…`/`firstFeed` i operasjonen, `plunges` og `plungeLayers` i `turning.cpp` |
| No Drag: veggene i et spor kjøres nedover | `GrooveFinish` og `finishGroove` i `turning.cpp` |
| Front Face som innkjøring for stikkstål | `ToolKind::GrooveFace`, `faceGroove` og `wallAtMarker` |
| Prosessgrupper i en mappe, til bruk i andre deler | `saveGroup`, `insertGroup`; filene er `.ncamproc` |
| Direkte bearbeiding av solider, med «profiler» for dreiing | Velg modellen eller flater på den: `modelProfile`, `turnLines`, `cad::touched` |
| Dobbeltklikk på en operasjon henter prosesser, valg og markører tilbake | `openOperation` |

## Forskjeller

- Et punkt kan dras forbi enden av hele formen. Forbi enden av en linje midt i formen må det gjøres med et tall, så det ikke skjer ved et uhell.
- GibbsCAM har egne markører for startelement og startpunkt. NordCAM har én markør, og elementet er det den står på.
- Vinkelen i inngang og utgang skrives direkte. GibbsCAM bruker «Off Part Dist» til det samme.
- «Annethvert stikk» og «stikk og drei sidelengs» er ikke fra GibbsCAM-manualen. NordCAM kontrollerer også diameterområdet for første stikk på plan.
- GibbsCAM kan skrive G74 og G75 for stikking. NordCAM skriver alle bevegelsene.

## Til fresingen

`Markers`, `markedLine`, `leadPath`, sirklene og prosessgruppene bruker bare punkter i et plan og kan brukes som de er. `leadPath` tar siden av kuttet som argument. Med- og motfres trenger i tillegg pilene for retning.

## Ikke laget ennå

- Pilene som velger retningen på kuttet.
- Å velge hvilke prosesstyper som vises (Customize Process Groups).
- Egen mating for inngang (Entry Feed), og linjen som slår på nesekompensering.
