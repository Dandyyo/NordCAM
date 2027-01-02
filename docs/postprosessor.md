# Postprosessoren

Postprosessoren gjør operasjonene om til et NC-program. Dette dokumentet forklarer alt en post kan bruke. Testen `Post.EverythingIsInTheManual` feiler når en verdi, en blokk eller en kode i posten mangler her, så **oppdater dette dokumentet i samme endring som posten**.

> **Tørrkjør alltid et nytt program.** Overføringen mellom spindlene og egen hjemposisjon er ikke prøvd på maskinen.

- [Hvor postene ligger](#hvor-postene-ligger)
- [Slik skrives en mal](#slik-skrives-en-mal)
- [Innstillinger i posten](#innstillinger-i-posten)
- [Blokkene, og når de skrives](#blokkene-og-når-de-skrives)
- [Verdier](#verdier)
- [Blokker som funksjoner](#blokker-som-funksjoner)
- [Millimeter og tommer](#millimeter-og-tommer)
- [Hjemposisjon](#hjemposisjon)
- [To spindler](#to-spindler)
- [Overføring mellom spindlene (Utility)](#overføring-mellom-spindlene-utility)
- [Fresing](#fresing)
- [Hva som kommer fra MDD, dokumentet og operasjonen](#hva-som-kommer-fra-mdd-dokumentet-og-operasjonen)
- [Kodene i Mazak-posten](#kodene-i-mazak-posten)
- [Feilmeldinger](#feilmeldinger)

## Hvor postene ligger

Postene er vanlige tekstfiler i mappen `posts/` ved siden av programmet. Posten velges under **Dokument → Postprosessor**. Mazak-posten er `posts/mazak-integrex-i450hs.lua`. Filen er skrevet i Lua, men de fleste endringer gjøres i maler som ser ut som koden selv. Ta en kopi før du endrer, og velg kopien i dokumentet for å prøve den. Posten for en 3-akset fres med Fanuc er `posts/fanuc-3-axis.lua`. Hver maskin sier i MDD hvilken post som velges sammen med den.

Skriptet har ikke tilgang til filer eller systemet, og det stoppes hvis det kjører for lenge.

## Slik skrives en mal

En mal er teksten mellom `[[` og `]]`. Den skrives til programmet slik den står, bortsett fra det som står i krøllparenteser.

| Skrivemåte | Betydning | Eksempel |
|---|---|---|
| `{navn}` | Verdien. Desimaltall skrives uten unødige nuller, og hele tall får punktum. | `{feed}` gir `.25` |
| `{navn:3}` | Heltall fylt opp med nuller | `{tool:3}` gir `007` |
| `{X}` `{Y}` `{Z}` `{F}` | Bokstav og verdi, skrives alltid | `X52.4` |
| `{x}` `{y}` `{z}` `{f}` | Bokstav og verdi, bare når verdien er endret | `X52.4` eller ingenting |
| `{G0}` til `{G3}` | Koden, bare når den ikke alt er aktiv | `G0` |
| `{navn?tekst}` | Teksten skrives bare når verdien er satt. 0 og tom tekst teller som ikke satt. | `{comment?( }` |
| `{?navn}` først på linjen | Linjen skrives bare når verdien er satt. 0 og tom tekst teller som ikke satt. | `{?css}G96S{speed}` |
| `{!navn}` først på linjen | Linjen skrives bare når verdien *ikke* er satt | `{!css}G97S{rpm}` |

- Punktum går inn i en verdi: `{spindle.wcs}`, `{thread.depth}`, `{job.length}`.
- En linje som ender opp tom, blir borte. En linje som er tom i malen, blir stående.
- Skriver du et navn som ikke finnes, stopper posten med feilmelding i stedet for å skrive feil kode.

## Innstillinger i posten

| Navn | Betydning |
|---|---|
| `name` | Navnet på maskinen |
| `extension` | Filendelsen som navnet på programmet får når det foreslås, `EIA` |
| `line_ending` | Linjeskift. `"\r\n"` for Mazak. |
| `decimals` | Største antall desimaler i millimeter |
| `decimals_inch` | Største antall desimaler i tommer. 5, så matingen blir nøyaktig nok. Ikke prøvd på maskinen. |
| `home` | Vanlig hjemposisjon, `x` og `z` i maskinkoordinater, alltid i millimeter. Brukes når dokumentet ikke har en egen. |
| `spindles` | Kodene for hver spindel. Den første er hovedspindelen, den andre er andre spindel. |
| `titles` | Navnet hver prosess får i programmet |
| `milling` | Kodene for fresespindelen: `milling.cw`, `milling.ccw` og `milling.stop` |
| `compensation` | Radiuskorreksjon i fresing: `left`, `right` og `off`. Er maler, så Fanuc kan ha `G41D{tool}`. Uten den brukes G41, G42 og G40. |
| `cycles` | Koden for hver borsyklus, se [Fresing](#fresing) |
| `tap_feed` | Hva F betyr ved gjengetapping: `"pitch"` for stigningen, `"minute"` for mm/min |
| `tilts` | `true` når `mill_start` kan vippe hodet mellom fronten og siden. Uten den stopper NordCAM ved skrå plan. |
| `polar` | `true` når styringen har G12.1 (tilleggsvalg). `false` skriver korte G1-linjer med X, C og tiden for hver (G93) i stedet, uten G41 og G42. |
| `sub_lines` | Så mange like linjer må det være ved hver vinkel før de blir et underprogram |
| `sub_first` | Nummeret til det første underprogrammet |
| `optional_stop` | Kode for valgfri stopp etter en operasjon. Uten den brukes `M1`. |
| `program_stop` | Kode for programstopp etter en operasjon. Uten den brukes `M0`. |

Hver spindel i `spindles` har:

| Navn | Betydning | Hoved | Andre |
|---|---|---|---|
| `spindle.label` | Navnet i kommentarene | MAIN SPINDLE | 2ND SPINDLE |
| `spindle.select` | Velger spindelen | M901 | M902 |
| `spindle.wcs` | Nullpunkt | G54 | G55 |
| `spindle.turning` | Dreiemodus | M202 | M302 |
| `spindle.cw` | Start med klokken | M203 | M303 |
| `spindle.ccw` | Start mot klokken | M204 | M304 |
| `spindle.stop` | Stopper spindelen | M205 | M305 |
| `spindle.r` | R-ordet etter turtall og skjærefart | R1 | R2 |
| `spindle.open` | Åpner chucken | M206 | M306 |
| `spindle.close` | Lukker chucken | M207 | M307 |
| `spindle.axis` | Navnet på rotasjonsaksen | C | U |
| `spindle.mill` | Fresemodus, rotasjonsaksen kobles inn | M200 | M300 |
| `spindle.clamp` | Låser rotasjonsaksen | M210 | M310 |
| `spindle.brake` | Halv brems på rotasjonsaksen mens den dreier i kuttet | M211 | M311 |
| `spindle.unclamp` | Løsner rotasjonsaksen | M212 | M312 |
| `spindle.sync` | Begge spindlene roterer sammen, og denne styrer | M511 | M512 |
| `spindle.sync_off` | Spindlene roterer hver for seg igjen | M513 | M513 |

## Blokkene, og når de skrives

| Blokk | Når |
|---|---|
| `program_start` | Én gang først i programmet |
| `tool_change` | Når operasjonen har et annet verktøy, en annen B-vinkel, en annen spindel eller en annen dreieretning enn den forrige. Også når samme verktøy må hjem først: når noe står i veien, og etter et stopp. |
| `same_tool` | Når operasjonen fortsetter med samme verktøy rett etter den forrige, og veien dit er fri |
| `move` | For hver bevegelse. Uten denne blokken skriver NordCAM G0, G1, G2, G3 og G32 selv. Må være en funksjon, se under. |
| `spindle_speed` | Inne i et avstikk, der turtallet går ned før delen løsner. `rpm` er det nye turtallet, og det gjelder til neste `same_tool` eller `tool_end`. |
| `insert_change` | Midt i en grovdreiing, der programmet stopper for nytt skjær. Verktøyet står fritt når blokken kommer. Den må kjøre hjem, stoppe, starte spindel og kjøling igjen, og gå tilbake til `X` og `Z`, som er der verktøyet sto. Z kommer før X. |
| `thread_cycle` | Én gang for hver inngang når gjengesyklusen er valgt. Uten blokken skrives gjengen med G32. |
| `tool_end` | Etter siste operasjon med verktøyet |
| `transfer` | For en overføring mellom spindlene (Utility) |
| `mill_start` | Som `tool_change`, for en freseoperasjon. Også når samme verktøy går fra front til omkrets eller får en annen vipping. |
| `mill_same_tool` | Når en freseoperasjon fortsetter med samme verktøy og i samme plan |
| `mill_position` | Før hver av de neste vinklene i en operasjon |
| `rolled_on`, `rolled_off` | Rundt bevegelsene fra siden når C-aksen dreier i kuttet. Uten `rolled_on` stopper NordCAM når C-aksen skal dreie. |
| `polar_on`, `polar_off` | Det samme i fronten, når `polar` er `true` |
| `points_on`, `points_off` | Det samme i fronten, når `polar` er `false` |
| `hole_cycle` | Det første hullet ved en vinkel. Uten blokken skrives boringen med G0 og G1. |
| `hole_next` | Hvert hull etter det |
| `hole_end` | Når hullene ved en vinkel er ferdige |
| `mill_move` | For hver fresebevegelse. Uten blokken skriver NordCAM G0, G1, G2 og G3 selv. Må være en funksjon. |
| `mill_speed` | Når turtallet skal være et annet i spiralen ned, og når det vanlige kommer tilbake. Får `rpm`, `turn` og `dwell_ms`. |
| `mill_end` | Etter siste freseoperasjon med verktøyet |
| `mill_check` | I stedet for `mill_end` når verktøyet skal sjekkes, se [Verktøysjekk](#verktøysjekk) |
| `sub_call` | Kaller et underprogram. Uten blokken skrives linjene ved hver vinkel. |
| `subprogram` | Hvert underprogram, etter `program_end` |
| `code` | For «Legg til G-kode» |
| `program_end` | Én gang sist i programmet |

Rekkefølgen for en operasjon er: tekst før operasjonen, `tool_change` eller `same_tool`, bevegelsene, `tool_end`, tekst etter operasjonen, og til slutt stoppkoden når den er valgt under operasjonsdata. Tilkjøringen til første punkt ligger i `tool_change` og `same_tool`: først Z, så X. På vei hjem i `tool_end` går X først. Et verktøy som arbeider i et hull, begynner og slutter derfor alltid foran emnet, også når kuttet starter lenger inne. Med gjengesyklusen skriver NordCAM selv `G0Z…` inn til gjengen før `thread_cycle` og ut igjen etterpå.

Fortsetter det samme verktøyet, kontrollerer NordCAM veien fra siste punkt i den ene operasjonen til første punkt i den neste, først i Z og så i X. Står emnet, chucken eller bakkene i veien, kjører verktøyet hjem i mellom, og `tool_end` og `tool_change` brukes i stedet for `same_tool`.

Etter et stopp (`stop`) begynner neste operasjon alltid med `tool_change`, så verktøyet er hjemme mens maskinen står, og spindelen startes på nytt. Ved programstopp, og ved stopp for å måle, stoppes spindelen også. Slutter `tool_end` med det valgfrie stoppet, skrives ikke to stopp etter hverandre.

Etter `code`, `transfer` og egen tekst skrives alle modale verdier på nytt, for posten vet ikke hva som er endret.

## Verdier

### Om programmet

Brukes slik i `program_start` og `program_end`. I de andre blokkene står `job.` foran, for eksempel `{job.length}`.

| Navn | Betydning |
|---|---|
| `name` | Navnet på delen, slik det er skrevet |
| `title` | Navnet i store bokstaver, uten parenteser. Tegn styringen ikke har, skrives om: Æ blir AE, Ø blir OE, Å blir AA, og ⌀ blir D. Ø foran et tall blir også D. Det gjelder alle tekstene du skriver i delen og i verktøyene, også din egen G-kode. Det som står i selve posten, skrives som det er. |
| `number` | Programnummer |
| `file` | Navnet på filen til delen. Tomt før delen er lagret. |
| `revision` | Revisjonen fra jobbrapporten |
| `date` | Når programmet ble laget, for eksempel `2027-01-01 14:32` |
| `version` | Versjonen av NordCAM. Skriv `{date}`, `{version}`, `{file}` og numrene på operasjonene i malene, ikke i egne funksjoner. Da vet NordCAM at de ikke er en endring i delen. |
| `excerpt` | Operasjonene i programmet når bare noen er valgt, for eksempel `3-5`. Ellers tomt. |
| `part_comment` | Kommentaren fra dokumentet, én linje i parentes for hver linje |
| `length` | Lengden på delen |
| `inch` | Dokumentet er i tommer |
| `scale` | Det en millimeter er i enheten til programmet: 1, eller 1/25,4 i tommer |
| `machine` | Navnet på maskinen i MDD |
| `spindles` | Antall spindler i MDD, 1 eller 2 |
| `spindle_distance` | Avstanden mellom spindelnesene i MDD |
| `setup` | Ferdige kommentarlinjer med chuck og bakker for hver spindel som er slått på |
| `check.before` `check.code` `check.after` | Kodene for verktøysjekken fra MDD. I operasjonen som har sjekken, finnes de som `{check.before}` og så videre, uten `job.`. |
| `chucks` | Chuckene, `chucks[1]` for hovedspindelen og `chucks[2]` for andre spindel. Leses fra en funksjon. |

Hver chuck har:

| Navn | Betydning |
|---|---|
| `chuck.on` | Chucken er valgt i dokumentet og finnes i MDD |
| `chuck.name` | Navnet, for eksempel `12"` |
| `chuck.jaws` | Type bakker på engelsk, for eksempel `soft jaws` |
| `chuck.jaw_height` | Høyden på bakkene |
| `chuck.grip` | Hvor langt emnet står inn i bakkene |

### Hjemposisjonen

Finnes i alle blokkene.

| Navn | Betydning |
|---|---|
| `home.x` `home.z` | Dit verktøyet skal: verdien fra dokumentet når aksen er på, ellers den vanlige |
| `home.x_on` `home.z_on` | Om dokumentet har en egen verdi for aksen |
| `home.normal_x` `home.normal_z` | Den vanlige hjemposisjonen fra posten, uansett hva dokumentet sier |

### Om operasjonen

| Navn | Betydning |
|---|---|
| `operation` | Nummeret på operasjonen i operasjonslisten |
| `index` | Nummer på operasjonen i programmet, fra 1 uten hull |
| `sequence` | Løpenummer for verktøyskift, brukes etter N |
| `process` | `rough`, `contour`, `groove`, `thread`, `drill`, `cutoff`, `code`, `transfer`, `holes`, `mill_contour`, `mill_rough`, `mill_thread`, `mill_dynamic` eller `mill_3d` |
| `title` | Navnet på prosessen fra `titles` |
| `approach` | `outside`, `inside` eller `face`. Stikking på plan er `groove` med `face`. |
| `comment` | Kommentaren til operasjonen, tom når kommentarer er slått av under Innstillinger |
| `code` | Teksten i «Legg til G-kode» |
| `text_before` `text_after` | Egne linjer før og etter operasjonen. NordCAM skriver dem selv. |
| `stop` | 0 ingen, 1 valgfri stopp, 2 programstopp. NordCAM skriver koden selv. |
| `measure` `last_cut` | Finnes når operasjonen har kuttene før en måling: diameterne som skal måles, og hvor mye det siste kuttet tar (på diameteren, eller i Z på plan). NordCAM skriver dem foran stoppet, sammen for alle operasjonene som deler det. |
| `measured` | Operasjonen har kuttene før en måling. Stoppet etter den stopper også spindelen, selv om det er valgfritt. |
| `sub` | Operasjonen er på andre spindel |
| `spindle` | Kodene for spindelen til operasjonen, se tabellen over |
| `turn` | Startkoden for riktig dreieretning, `spindle.cw` eller `spindle.ccw` |
| `ccw` | Verktøyet skal ha spindelen mot klokken |

### Verktøy, fart og mating

| Navn | Betydning |
|---|---|
| `tool` | Verktøynummer |
| `suffix` | Suffiks på verktøyet, 01 i T001.01 |
| `tool_name` | Navnet på verktøyet. For bor i **Hull (fres)** står spissvinkelen etter navnet, for eksempel `140 DEG.`, hvis navnet ikke har den. |
| `next_tool` | Neste verktøy, som kan gjøres klart. Etter det siste er det det første igjen. |
| `b` | B-vinkelen. På andre spindel er den 180 minus vinkelen i verktøyet. |
| `nose_radius` | Neseradius |
| `css` | Konstant skjærefart er på |
| `speed` | Skjærefart i m/min, eller fot/min i tommer |
| `max_rpm` | Turtallsgrense med konstant skjærefart, ellers turtallet |
| `rpm` | Turtallet spindelen starter med. Med konstant skjærefart er det regnet ut fra diameteren verktøyet kjører til først. |
| `feed` | Mating per omdreining |
| `peck` | Lengden på hvert steg, 0 for ingen |
| `x` `z` | Første punkt. X er **diameter**. |
| `moves` | Alle bevegelsene, for funksjoner |
| `same_tool` | Verktøyet går rett videre fra operasjonen rett før |
| `from_home` | Verktøyet er det samme som i operasjonen rett før, men noe står i veien, så det kjører hjem først |
| `last_of_tool` | Dette er siste operasjon før verktøyskift |
| `stop_spindle` | Spindelen skal stoppes, fordi neste operasjon ikke bruker den samme veien, eller fordi det kommer et programstopp eller et stopp for å måle |

### Kjøling

Kodene kommer fra MDD, i rekkefølgen i tabellen der.

| Navn | Betydning |
|---|---|
| `coolant` | Den første kjølingen, som kan stå på samme linje som tilkjøringen |
| `coolant_more` | Resten, én linje for hver |
| `coolant_change` | Det som må endres når operasjonen fortsetter med samme verktøy. Tom når kjølingen er den samme. |
| `coolant_off` | Koden som slår av alt |

### Gjenger

Brukes i `thread_cycle`. Verdiene følger G276.

| Navn | Betydning |
|---|---|
| `thread.cycle` | Gjengesyklusen er valgt |
| `thread.start` | Z der gjengen starter |
| `thread.x` `thread.z` | Sluttpunktet, X som diameter |
| `thread.pitch` | Stigningen for én omdreining (stigning × innganger). Skrives etter F. |
| `thread.starts` | Antall innganger |
| `thread.distance` | Avstanden i Z mellom inngangene |
| `thread.depth` | Gjengedybde, radius |
| `thread.first` | Første kutt, radius |
| `thread.allowance` | Sletteavsetning, diameter |
| `thread.passes` | Antall slettkutt |
| `thread.run_out` | Utløp i tideler av stigningen |
| `thread.angle` | Vinkelen på innmatingen, 0 for rett inn |
| `thread.taper` | Konisk forskjell i radius, 0 for sylindrisk |
| `thread.taper_word` | `R` og verdien, tom for sylindrisk gjenge |

### Overføring

`from`, `to` og `sync` finnes i alle operasjoner, resten i `transfer`.

| Navn | Betydning |
|---|---|
| `from` | Kodene for spindelen som gir fra seg delen, for eksempel `{from.open}` |
| `to` | Kodene for spindelen som tar imot |
| `sync` | Operasjonen er avstikket med delen i begge chuckene, så spindlene skal rotere sammen |
| `transfer.w` | W i maskinkoordinater der pressingen starter |
| `transfer.press` | Lengste vei andre spindel presser |
| `transfer.feed` | Matingen under pressing, per minutt |
| `transfer.thrust` | Presskraft i prosent. 0 betyr at den ikke skrives. |
| `transfer.hold` | Begge chuckene blir lukket, og et avstikk kommer etterpå |
| `transfer.orient` | Spindlene skal dreies til en vinkel først |
| `transfer.c1` `transfer.c2` | C på hovedspindelen, og U på andre spindel |

### Fresing

Finnes bare når operasjonen er en freseoperasjon. X, Y og Z er i planet til operasjonen, der Z peker mot verktøyet. **X er radius**, ikke diameter.

| Navn | Betydning |
|---|---|
| `mill` | Verdiene under. Bruk `{?mill}` for å se om operasjonen er fresing. |
| `milling` | Kodene for fresespindelen fra posten |
| `check` | Finnes bare i den siste freseoperasjonen før verktøybyttet, når verktøyet skal sjekkes. Har kodene fra MDD og `check.tolerance`. |
| `check.tolerance` | Største avvik, det som står etter E. Det minste når flere operasjoner etter hverandre har sitt eget. |
| `x` `y` `z` | Det første stedet ved denne vinkelen, og den sikre høyden |
| `c` | Vinkelen til rotasjonsaksen, fra 0 til 360. For andre spindel er den regnet om til U. |
| `turned` | Vinkelen er en annen enn den forrige |
| `raise` | Verktøyet må opp før det flyttes, for denne operasjonen har en høyere sikker høyde |
| `second_front` | Operasjonen er i fronten eller skrått på andre spindel, og trenger to G68 |
| `sub_number` | Nummeret på underprogrammet, i `sub_call` og `subprogram` |
| `mill.around` | Fra siden (B90) |
| `mill.front` | I fronten |
| `mill.tilted` | Med hodet vippet mellom fronten og siden. Posten må ha `tilts = true`, ellers stopper NordCAM. |
| `mill.tilt` | Vippingen fra fronten, fra 0 til 90. `b` er vinkelen til maskinen. |
| `mill.turning` | C-aksen dreier i kuttet. Da er `y` i bevegelsene ordet til C-aksen (C eller U), og ilgang skrives med `mill.rapid_feed`. |
| `mill.polar` | C-aksen dreier, i fronten. `y` er en lengde på tvers av X. |
| `mill.rolled` | C-aksen dreier, fra siden. `y` er grader. |
| `mill.radius` | Radien som formen fra siden er rullet rundt |
| `mill.rapid_feed` | Matingen som skrives i stedet for ilgang mens C-aksen dreier: 5000 mm/min |
| `mill.work` | `drill`, `chip`, `peck`, `tap`, `ream` eller `spiral` |
| `mill.safe` | Høyden over alt, der aksen kan dreies |
| `mill.retract` | Høyden der matingen starter |
| `mill.bottom` | Bunnen, målt til spissen |
| `mill.over` | Verktøyet må opp til den sikre høyden mellom hullene |
| `mill.feed` | Mating per minutt |
| `mill.plunge` | Mating rett ned, per minutt |
| `mill.comp_edge` | Operasjonen bruker G41 eller G42, og programmet har kanten av fresen |
| `mill.comp_centre` | Operasjonen bruker G41 eller G42, og programmet har banen til senteret |
| `mill.comp_radius` | Radien som skal stå i verktøytabellen når programmet har kanten av fresen |
| `mill.dwell` | Sekunder i bunnen |
| `dwell_ms` | I `mill_speed`: hvor lenge verktøyet venter etter at turtallet er skrevet, i millisekunder (`G4P1500` er 1,5 s). Mangler når det ikke skal vente. |
| `mill.check` `mill.check_tolerance` | Haken for verktøysjekk i denne operasjonen, og avviket som er skrevet der. Bruk `check` for å vite om sjekken skal skrives. |
| `mill.smooth_on` `mill.smooth_off` | Kodene som jevner ut banen, ferdig med tallet, når haken er på i operasjonen. De kommer fra MDD. NordCAM skriver dem selv på egne linjer: den første etter innkjøringen, den andre etter siste bevegelse. Posten trenger ingenting for dem. |
| `mill.pitch` | Stigningen til gjengetappen eller til gjengen som freses |
| `mill.stations` | Vinklene, for funksjoner. Hver har `c`, `holes` med `x` og `y`, og `moves`. |
| `cycle` | Verdiene under, i `hole_cycle` og `hole_next` |
| `cycle.code` | Koden for syklusen, fra `cycles` |
| `cycle.back` | `G99` tilbake til `mill.retract`, eller `G98` helt opp |
| `cycle.bottom` `cycle.retract` | Bunnen, og høyden der matingen starter |
| `cycle.q` | `Q` og lengden på hvert steg, ellers tom |
| `cycle.p` | `P` og ventetiden i millisekunder, ellers tom |
| `cycle.f` | Matingen. Ved gjengetapping bestemmer `tap_feed` hva den er. |
| `cycle.tap` | Syklusen er gjengetapping |

En fresebevegelse har:

| Navn | Betydning |
|---|---|
| `mill_move.kind` | `rapid`, `feed` eller `arc` |
| `mill_move.x` `mill_move.y` `mill_move.z` | Sluttpunktet. X er radius. Med radiuskorreksjon er det kanten eller senteret av fresen, slik det er valgt i dokumentet. |
| `mill_move.f` | Mating per minutt |
| `mill_move.r` | Radius på buen |
| `mill_move.ccw` | Buen går mot klokken (G3) |
| `mill_move.i` `mill_move.j` | Fra start av buen til sentrum |
| `mill_move.comp` | `left`, `right` eller `off` når radiuskorreksjonen slås på eller av i denne bevegelsen, ellers tom |

### Bevegelser

En funksjon kan gå gjennom `moves`. Hver bevegelse har:

| Navn | Betydning |
|---|---|
| `move.kind` | `rapid`, `feed`, `arc` eller `thread` |
| `move.x` `move.z` | Sluttpunktet. X er diameter. |
| `move.f` | Mating |
| `move.rpm` | Fast turtall fra og med denne bevegelsen. Finnes bare der turtallet er satt ned i et avstikk. |
| `move.r` | Radius på buen |
| `move.ccw` | Buen går mot klokken (G3) |
| `move.i` `move.k` | Fra start av buen til sentrum, som radius |

En kontur med egen inngang eller utgang begynner eller slutter med en linje og en bue. De kommer som vanlige `feed`- og `arc`-bevegelser, så posten trenger ikke noe eget for dem.

### Stikking

Alle strategiene for stikking, utvendig, innvendig og på plan, kommer som vanlige `rapid`-, `feed`- og `arc`-bevegelser. Posten skriver dem med G0, G1, G2 og G3. Den bruker ikke G74 og G75, for de er ikke kontrollert mot maskinen. Sponbryting er skrevet ut steg for steg, og `move.f` har egen mating der stikket går i fullt materiale.

X og Z gjelder for hjørnet som er valgt under **Målt hjørne** i verktøyet:

| Stikkstål | Vanlig | Det andre valget |
|---|---|---|
| Utvendig og innvendig | Hjørnet nærmest chucken | Hjørnet lengst fra chucken |
| Plan | Hjørnet nærmest senter | Hjørnet lengst fra senter |

Valget må stemme med hjørnet som er målt inn på maskinen. Er det feil, blir sporet flyttet en skjærbredde. **Koden for stikking er ikke prøvd på maskinen. Tørrkjør den først.**

## Blokker som funksjoner

En blokk kan være en funksjon når en mal ikke strekker til. Den får operasjonen og `api`, og returnerer teksten:

```lua
tool_end = function(op, api)
  if op.last_of_tool then return "G97\nM1" end
end,

move = function(m, api)            -- får én bevegelse, ikke operasjonen
  return api.move(m)
end,
```

| Funksjon | Hva den gjør |
|---|---|
| `api.number` | `api.number(v)` skriver et tall slik malene gjør |
| `api.modal` | `api.modal("X", v)` gir bokstav og verdi, eller tom tekst når verdien ikke er endret |
| `api.force` | `api.force("X", v)` gir alltid bokstav og verdi |
| `api.motion` | `api.motion("G1")` gir koden, eller tom tekst når den alt er aktiv |
| `api.reset` | `api.reset("X", "motion")` glemmer verdiene, så de skrives neste gang |
| `api.render` | `api.render(mal, op)` fyller ut en mal |
| `api.emit` | `api.emit("tool_end", op)` skriver en annen blokk rett til programmet |
| `api.move` | `api.move(m)` skriver en bevegelse på vanlig måte |
| `api.mill_move` | `api.mill_move(m)` gjør det samme for en fresebevegelse |

`api` finnes også som `post.api`.

## Millimeter og tommer

Enheten velges under **Dokument → Enhet**. Alle lengder, matinger og hastigheter kommer ferdig omregnet til posten, så malene er de samme for begge. Det eneste malen må gjøre selv, er å skrive riktig kode:

```
{?inch}G20
{!inch}G21
```

- NordCAM regner alltid i millimeter innvendig og deler på 25,4 når programmet skrives.
- Egen G-kode og egne linjer før og etter en operasjon skrives slik de står. De regnes **ikke** om når enheten byttes.
- Vanlig hjemposisjon i posten (`home`) står alltid i millimeter.
- Verktøydata på maskinen må stå i samme enhet som maskinen er satt opp med. **Et program i tommer er ikke prøvd på maskinen. Tørrkjør det først.**

## Hjemposisjon

**Dokument → Hjemposisjon** har en bryter og en verdi for X og for Z. De virker hver for seg:

| X | Z | Koden |
|---|---|---|
| av | av | `G0G53X0.Y0.` og `G53Z0.` |
| på, -150 | av | `G0G53X-150.Y0.` og `G53Z0.` |
| av | på, -300 | `G0G53X0.Y0.` og `G53Z-300.` |
| på, -150 | på, -300 | `G0G53X-150.Y0.` og `G53Z-300.` |

- Tallet skrives etter G53 slik det står. Det er altså **maskinkoordinater**, ikke avstand fra delen.
- Posisjonen brukes først i programmet og etter hvert verktøy. Verktøyskiftet skjer der, så det må være plass til det.
- X går før Z, som før. Y går alltid til 0.
- Ved overføring mellom spindlene går verktøyet alltid til den vanlige hjemposisjonen, for andre spindel trenger hele veien fri.
- NordCAM kontrollerer ikke kjøringen til og fra hjemposisjonen for kollisjon.

## To spindler

Antall spindler og avstanden mellom dem står i MDD. For Integrex i-450H S er det to spindler med 1500 mm mellom.

Alt på andre spindel er programmert med Z0 på den ferdige fronten der: bakenden av en del som kom fra hovedspindelen, eller fronten av en del med eget emne. Z peker motsatt vei, så posten bytter fortegn på Z og snur G2 og G3. B blir 180 minus vinkelen i verktøyet. Turtall og grense får `R2` i stedet for `R1`.

Har maskinen én spindel i MDD, stopper posten når en operasjon ligger på andre spindel.

## Overføring mellom spindlene (Utility)

Prosessen **Utility** flytter delen fra hovedspindelen til andre spindel, eller tilbake. Begge spindlene står stille. Hele delen følger med, også det som er igjen av emnet, og er emnet for operasjonene på den andre spindelen.

| Linje | Hva som skjer |
|---|---|
| `G0G53X0.Y0.` `G53Z0.` | Verktøyet går hele veien hjem |
| `M901` (tilbake: `M902`) | Spindelen som har delen, er den valgte |
| `M302` | Andre spindel i dreiemodus |
| `M200` `G0C…` `M300` `G0U…` | Bare når vinkel er valgt: hovedspindelen dreies til sin C, og andre spindel til sin U. U er navnet på C-aksen til andre spindel. |
| `M306` (tilbake: `M206`) | Chucken som tar imot, åpner |
| `M540` | Overføringsmodus på |
| `G0G53W…` | Andre spindel kjører til der pressingen starter |
| `#3030=…` | Bare når presskraft er valgt. Krever at bit 0 i parameter TC150 er 1, ellers gir maskinen alarm 846. |
| `M508` | Pressing på |
| `G91G31W-…F…` | Andre spindel presser seg inn, høyst så langt som du har skrevet |
| `G90` | Tilbake til absolutte mål |
| `M202` (tilbake: `M302`) | Spindelen som gir fra seg, i dreiemodus |
| `M509` `M541` | Pressing av, overføringsmodus av |
| `M307` (tilbake: `M207`) | Chucken som tar imot, lukker |
| `M206` (tilbake: `M306`) | Chucken som gir fra seg, åpner |
| `M902` (tilbake: `M901`) | Spindelen som tok imot, har nå delen og velges |
| `M302` (tilbake: `M202`) | Spindelen som tok imot, i dreiemodus |
| `G0G53W0.` | Andre spindel går hjem |
| `M1` | Valgfri stopp |

**W** er maskinposisjonen til andre spindel, og 0 er helt hjemme. Mål den på maskinen. Knappen **Foreslå fra chuckene** regner den ut fra målene på chuck og bakker, emnet og avstanden i MDD, og stopper 10 mm før bakkene møter delen. Pressveien settes da til 12 mm. Forslaget er bare så godt som målene.

Hva som er sikkert, og hva som må prøves:

- **Valget av spindel er annerledes enn i manualen.** Eksempelet på side 18-4 velger `M902` før delen flyttes fra hovedspindelen. Posten skriver `M901` først og `M902` når delen er kommet over, slik brukeren kjører maskinen. Eksempelet på side 13-174 har ingen av dem.
- `G0U…` for andre spindel står i manualen, sammen med `M300`.
- Resten av rekkefølgen til andre spindel er den samme som i eksemplene i Mazaks programmeringsmanual for SmoothAi (side 13-174 og 18-4).
- Manualen for SmoothAi har ikke et eksempel den andre veien, og den nevner ikke `M207`. Begge deler er tatt fra Mazaks manual for Integrex e-serien. **Sjekk `M207` mot M-kodelisten til maskinen.**
- Manualen skriver W i arbeidskoordinater i eksemplene. Posten bruker `G53`, som manualen viser for W på side 14-15, så posisjonen ikke avhenger av nullpunktet.
- Overføringen skjer alltid med begge spindlene i ro. De roterer bare sammen under et avstikk, se under.

### Avstikk med delen i begge chuckene

Er **Hold begge chuckene lukket for et avstikk** valgt i Utility, slutter overføringen etter at chucken som tar imot er lukket. Den andre åpner ikke, og andre spindel blir stående. Neste operasjon må være et avstikk på spindelen som gir fra seg delen, og det må gå helt gjennom. Ellers skrives det ikke noe program.

Avstikket er et vanlig verktøyskift med dette i tillegg:

| Linje | Hva som skjer |
|---|---|
| `M202` `M302` | Begge spindlene i dreiemodus |
| `M511` (fra andre spindel: `M512`) | Spindlene roterer sammen. Den som gir fra seg delen, styrer. |
| `G97S…M203R1` og resten av avstikket | Som et vanlig avstikk |
| `M205` | Spindlene stopper |
| `G0G53X0.Y0.` `G53Z0.` | Verktøyet går hjem |
| `M513` | Synkroniseringen av |
| `M902` `M302` | Spindelen som har fått delen, velges |
| `G0G53W0.` | Andre spindel går hjem med delen |

> **Ikke prøvd på maskinen.** `M511`, `M512` og `M513` er hentet fra Mazaks manual for Integrex e-serien. Sjekk dem mot M-kodelisten til maskinen før første bruk, og kjør uten emne først. Verktøyskiftet skjer mens andre spindel står inntil delen, så se etter at det er plass. Turtallsgrensen i prosessen må passe for begge chuckene.

## Fresing

En freseoperasjon har et plan (front eller omkrets), en startvinkel og et antall steder. Rotasjonsaksen er låst mens verktøyet arbeider, bortsett fra når [C-aksen dreier i kuttet](#c-aksen-dreier-i-kuttet). For Mazak blir det slik:

| Linje | Hva som skjer |
|---|---|
| `M901` `G54` `M200` | Spindelen velges og settes i fresemodus. Andre spindel: `M902` `G55` `M300`. |
| `M212` | Aksen løsnes. Andre spindel: `M312`. |
| `G97S…M3` | Fresespindelen starter |
| `G10.9X0.` | X i radius |
| `G68X0.Y0.Z0.I0J1K0R0.` | Front: X og Y er planet, og Z peker ut av delen |
| `G68X0.Y0.Z0.I0J1K0R90.` | Omkrets, med B90: X går innover i delen fra Z0, Y er til siden, og Z er avstanden fra senter |
| `G68…J1K0R180.` og `G68…K1R180.` | Fronten på andre spindel, med B180 |
| `G17` | Planet |
| `G0G94Y…Z…C…` og `X…` | Til over det første stedet. Fra siden: `X…Y…C…` og så `Z…`, så maskinens X alltid går sist. |
| `M210` | Aksen låses. Andre spindel: `M310`. |
| `G99G81…` | Borsyklusen, med én linje for hvert hull etter det første |
| `M212` `G0…C60.` `M210` | Neste vinkel |
| `M212` `G69` `G10.9X1.` `M5` | Aksen løsnes, G68 av, X i diameter, fresespindelen stopper |

- Verktøybytte er ikke lov mens G68 er på. Derfor står `G69` før verktøyet går hjem.
- **Vinkelen.** C på hovedspindelen er vinkelen sett forfra, mot klokken. U på andre spindel er vinkelen med motsatt fortegn, fordi delen der er snudd. Fra siden på andre spindel byttes også fortegnet på X og Y.
- Er linjene like ved hver vinkel, og minst `sub_lines` av dem, skrives de én gang etter `M30` og kalles med `M98H…`.

### C-aksen dreier i kuttet

Med **C-akse: Dreier under kuttet** i Rotasjon beveger X og C seg sammen, og Y står i senterlinjen. Oppsettet er som over, men `M211` (andre spindel `M311`) står i stedet for `M210`. Rundt bevegelsene ved hver vinkel står:

| Linje | Hva som skjer |
|---|---|
| `G17G91X0.C0.` og `G90` | Forteller styringen hvilke to akser planet har. Null i G91 flytter ingenting. |
| `G07.1C50.` … `G07.1C0.` | Fra siden: sylinderinterpolasjon på, med radien formen er rullet rundt, og av igjen. C er i grader. Buer, mating og radiuskorreksjon regnes på den radien. |
| `G12.1` … `G13.1` | I fronten: polarinterpolasjon på og av. C er en lengde i mm på tvers av X. |
| `G93` … `G94` | I fronten uten G12.1: hver linje har X, C i grader, og F som er én delt på minuttene linjen tar |

- **G12.1 teller C fra der aksen står når koden leses** (manualen side 6-24). NordCAM dreier derfor til vinkelen først, med verktøyet rett over X, og går så rundt til starten av banen. Linjene blir like ved hver vinkel.
- **Fra siden** dreier ingen linje mer enn 90°, for styringen tar korteste vei til en vinkel (side 6-49). C går over 360 når banen går mer enn én gang rundt, og aldri under 0.
- **Andre spindel i fronten** er speilvendt: U har motsatt fortegn, G2 og G3 er byttet, og det samme er G41 og G42. Fra siden er bildet dreid en halv omgang, så der er buene som på hovedspindelen.
- Ilgang mens C-aksen dreier skrives som G1 med 5000 mm/min.

> **Ikke prøvd på maskinen.** Linjene for G07.1 er bygd opp som i et program som går i maskinen, på andre spindel. G12.1 er bare hentet fra manualen (side 6-23 til 6-26), og er et tilleggsvalg i styringen. Gir den alarm, sett `polar = false` i posten. Tørrkjør med verktøyet godt unna delen. Se særlig etter at C dreier riktig vei, at den andre vinkelen kommer på riktig sted, og at fronten på andre spindel ikke blir speilvendt.

### Verktøysjekk

Har en freseoperasjon haken **Sjekk om verktøyet er brukket etterpå**, måles verktøyet i måleføleren (TOOL EYE) før neste verktøy kommer inn. Da skrives `mill_check` i stedet for `mill_end`. Kodene for selve sjekken står i MDD, og E kommer fra operasjonen:

| Linje | Hva som skjer |
|---|---|
| `M212` `G69` `G10.9X1.` | Som i `mill_end`: aksen løsnes, G68 av og X i diameter. Andre spindel: `M312`. |
| `M5` `M9` | Fresespindelen og kjølingen av |
| `G30P3G91X0.Y0.` `G30P3G91Z0.` | Hjem til det tredje referansepunktet, først X og Y og så Z |
| `G90G0B0.` | Absolutte mål igjen, og B til 0 |
| `G0G43` `G98G0` | Lengdekorreksjon på, som i programmet linjene er hentet fra |
| `M283` | Måleføleren ut. Fra MDD. |
| `G136B1J9M1Q52E.5` | Målingen. Alt foran E er fra MDD, og E er avviket i operasjonen. |
| `M284` | Måleføleren inn. Fra MDD. |
| `M5` | Fresespindelen av |
| `G0G53X0.Y0.` `G53Z0.` | Hjem igjen, til hjemposisjonen i dokumentet når den har en egen |
| `M9` `M1` | Kjøling av, og valgfri stopp |

- **Flere operasjoner etter hverandre med samme verktøy** får én sjekk, etter den siste av dem, uansett hvilken av dem som har haken. Det gjelder også når verktøyet er hjemme mellom dem. Har flere av dem hvert sitt avvik, brukes det minste.
- **Kommer verktøyet tilbake** etter et annet verktøy, sjekkes det på nytt der operasjonene har haken.
- I G136 betyr `B1` at verktøyet sjekkes for brudd, `J` er toleransen for slitasje i Z, `M1` er målestedet (utvendig, normal), og `Q52` er måling i TOOL EYE (manualen side 17-7).
- **E virker bare når bit 1 i parameter K281 er 1.** Ellers bruker styringen parameter K20 i stedet. Den bruker også K20 når E er større enn K20 (side 17-7 til 17-9).

> **Ikke prøvd på maskinen fra NordCAM.** Linjene er de samme som i et program som går i maskinen, bortsett fra at `GG90B0.` der er skrevet `G90G0B0.`, og at linjen hjem har `G0` foran `G53`. Tørrkjør første gang, og se at verktøyet har plass til B0 ved det tredje referansepunktet.

### Radiuskorreksjon

Med **Radiuskorreksjon** i Kontur (fres) slås G41 eller G42 på i den rette linjen inn mot formen, og av med G40 i den rette linjen ut igjen. Med fresespindelen med klokken gir medfresing G41 og motfresing G42. Dokumentet bestemmer hva programmet har, og hva som skal stå i verktøytabellen:

| Dokument → Innstillinger for bearbeiding | Programmet har | Verktøytabellen har | Kommentaren i programmet |
|---|---|---|---|
| Kanten av fresen | Formen | Hele radien | `( G41/G42: CUTTER RADIUS 5. IN THE TOOL TABLE )` |
| Senteret av fresen | Banen til senteret | Bare avviket, 0 for en fres med riktig mål | `( G41/G42: ONLY THE DIFFERENCE IN THE TOOL TABLE )` |

**Gjenge (fres)** med radiuskorreksjon starter i midten av hullet: en rett linje med G41 eller G42, en bue inn på gjengen, og det samme ut igjen med G40. Med kanten av fresen har programmet diameteren tennene når ut til.

**Feil verdi i tabellen gir feil mål på hele radien.** Kontroller tabellen mot kommentaren før programmet kjøres. Med fasefres er radien målt i høyden der skjæret møter kanten, ikke den største radien.

| Syklus | `cycles` | Mazak | Fanuc |
|---|---|---|---|
| Boring | `drill` | G81 | G81 |
| Boring med venting i bunnen | `dwell` | G82 | G82 |
| Sponbryting | `chip` | G73 | G73 |
| Dypboring, helt ut for hvert steg | `peck` | G83 | G83 |
| Brotsj og utboring, mating ut igjen | `ream` | G85 | G85 |
| Gjengetapp | `tap` | G84.2, F er stigningen | M29 og G84, F er mm/min |
| Venstregjenget tapp | `tap_left` | G84.3 | M29 og G74 |

**Start nede i et hull.** Med **Matingen starter** på noe annet enn overflaten er R i syklusen nede i hullet, `Klaring` over der boret møter materiale, og `G98` tar boret helt opp etter hvert hull. Dypboring skrives da uten syklus, med G0 og G1, fordi G83 bare går tilbake til R mellom stegene og ikke helt ut av hullet. Hull i dreiing skrives alltid med G0 og G1.

> **Ikke prøvd på maskinen.** Rekkefølgen, G68, G81 og M98H er bygd opp som i et program som går i maskinen. Retningen på C, `G82`, `G73`, `G83`, `G85` og gjengetappingen er bare hentet fra manualen for SmoothAi (side 13-9 til 13-26). G84.2 er et tilleggsvalg i styringen. Tørrkjør med verktøyet godt unna delen, og se at hullene kommer på riktig side når vinkelen ikke er 0.

## Hva som kommer fra MDD, dokumentet og operasjonen

| Sted | Verdier |
|---|---|
| **MDD** | Navn, antall spindler, avstand, chuckene maskinen har, kjølekodene, kodene for verktøysjekk |
| **Dokument** | Enhet, delnavn, programnummer, kommentar, emne og dellengde for hver spindel, chuck og bakker for hver spindel, hjemposisjon |
| **Operasjon** | Verktøy, fart, mating, kjøling, verktøysjekk og avviket, spindel, gjenger, overføring, egne linjer og stopp |
| **Posten** | Alle M- og G-koder bortsett fra kjøling og verktøysjekk, vanlig hjemposisjon, rekkefølgen i programmet |

## Kodene i Mazak-posten

| Kode | Betydning |
|---|---|
| G0, G1, G2, G3, G32 | Ilgang, rett linje, bue med og mot klokken, gjengekutt |
| G18 | ZX-planet |
| G20, G21 | Tommer og millimeter |
| G90, G91 | Absolutte og inkrementelle mål |
| G30 | Til et referansepunkt. P3 er det tredje. Skrives med G91, så bare aksene på linjen går dit. |
| G31 | Bevegelse som stopper på signal, brukes til pressing |
| G40, G49, G69, G80 | Slår av radiuskorreksjon, lengdekorreksjon, koordinatdreining og borsyklus |
| G43 | Lengdekorreksjon på, før verktøysjekken |
| G53 | Maskinkoordinater, gjelder bare linjen den står på |
| G54, G55 | Nullpunkt for hoved- og andre spindel |
| G61.1 | Styringen jevner ut banen i fresing. P velger en av strategiene som er satt opp i styringen. Koden står i MDD, så andre styringer har sin egen. |
| G64 | Vanlig kjøring igjen, etter G61.1 |
| G92 | Turtallsgrense |
| G17 | XY-planet, for fresing |
| G41, G42 | Radiuskorreksjon til venstre og høyre for retningen, i fresing. Radien hentes fra verktøytabellen. |
| G07.1 | Sylinderinterpolasjon: formen rulles rundt en sylinder med denne radien. 0 slår av. |
| G12.1, G13.1 | Polarinterpolasjon på og av: X og C virker som X og Y i fronten |
| G93 | Mating som tid: F er én delt på minuttene linjen tar |
| G68 | Dreier koordinatene så planet ligger på tvers av verktøyet |
| G98, G99 | Etter hvert hull: helt opp, eller til R |
| G73, G81, G82, G83, G85 | Borsykluser, se [Fresing](#fresing) |
| G84.2, G84.3 | Synkron gjengetapping, høyre og venstre |
| G94, G95 | Mating per minutt og per omdreining |
| G96, G97 | Konstant skjærefart på og av |
| G10.9 | X som diameter (X1.) eller radius (X0.) |
| G276 | Gjengesyklus. Går tilbake til X-en der den startet. |
| H | Verktøydata for lengden, samme nummer som verktøyet |
| M0, M1 | Programstopp og valgfri stopp |
| M6, T | Verktøyskift. `T001.01T7M6` skifter til 1 og gjør klar 7. |
| M30 | Slutt på programmet |
| M3, M4, M5 | Fresespindelen med og mot klokken, og stopp |
| M98, M99 | Kaller et underprogram i samme fil (H er N-nummeret), og går tilbake |
| M210, M212, M310, M312 | Låser og løsner C på hovedspindelen, og U på andre spindel |
| M211, M311 | Halv brems på C og U mens aksen dreier i kuttet |
| M107, M108 | Låser og løsner B-aksen |
| M200, M300 | C-aksen på hovedspindelen og U-aksen på andre spindel |
| U | C-aksen til andre spindel |
| M202 til M205 | Hovedspindel: dreiemodus, med klokken, mot klokken, stopp |
| M302 til M305 | Andre spindel: det samme |
| M203, M204, M303, M304 | Starter spindelen med og mot klokken |
| M206, M207 | Hovedchuck åpen og lukket |
| M306, M307 | Andre chuck åpen og lukket |
| M250 | Fulgte med i programmene posten er laget etter. Betydningen er ikke slått opp. |
| M508, M509 | Pressing med andre spindel på og av |
| M511, M512, M513 | Spindlene roterer sammen med hovedspindelen som styrer, med andre spindel som styrer, og av |
| M540, M541 | Overføringsmodus på og av |
| M901, M902 | Velger hoved- og andre spindel |

Kjølekodene (M8, M9, M51, M131 og M100 til M106) og kodene for verktøysjekken (M283, G136 og M284) står i MDD, ikke i posten.

## Kodene i Fanuc-posten

Posten er for en vanlig fres med tre akser. Foreløpig skriver den hull, konturer, grovfresing, dynamisk fresing og gjenger. Kodene er de vanlige, men M-koder og verktøyskift varierer fra maskin til maskin. Den er ikke prøvd på noen maskin.

| Kode | Betydning |
|---|---|
| `%` og O-nummer | Start og slutt på filen, og programnummeret med minst fire siffer |
| G17 | XY-planet |
| G20, G21 | Tommer og millimeter |
| G40, G49, G80 | Slår av radiuskorreksjon, lengdekorreksjon og borsyklus |
| G90, G91 | Absolutte og inkrementelle mål |
| G94 | Mating per minutt |
| G28 | Til referansepunktet. Skrives alltid med G91: uten den går Z først til nullpunktet på delen. |
| G0, G1, G2, G3 | Ilgang, rett linje, bue med og mot klokken |
| G41, G42, D | Radiuskorreksjon til venstre og høyre. D er korreksjonen med samme nummer som verktøyet. |
| G43, H | Lengden på verktøyet, med samme nummer som verktøyet |
| G73, G81, G82, G83, G84, G74, G85 | Borsykluser, se [Fresing](#fresing) |
| G98, G99 | Etter hvert hull: helt opp, eller til R |
| M29 | Gjengetappingen som kommer, er synkron. Noen maskiner bruker en annen kode. |
| M6, T | Verktøyskift |
| G54 | Nullpunktet på delen |
| M3, M4, M5 | Spindel med og mot klokken, og stopp |
| M9 | Kjøling av |
| M30 | Slutt på programmet |

## Feilmeldinger

| Melding | Hva du gjør |
|---|---|
| `unknown name {…}` | En mal bruker et navn som ikke finnes. Sammenlign med tabellene over. |
| `the post processor has no insert_change block …` | Posten er eldre enn stoppet for nytt skjær. Kopier blokken `insert_change` fra Mazak-posten, eller sett **Stopp for nytt skjær** til **Ingen stopp**. |
| `the post processor has no spindle_speed block …` | Posten er eldre enn valget av turtall i slutten av et avstikk. Kopier blokken `spindle_speed` fra Mazak-posten, eller sett **Største turtall der** til **Ingen endring**. |
| `the post processor has no transfer block` | Posten er eldre enn Utility. Kopier blokken `transfer`, og `open` og `close` for spindlene, fra Mazak-posten. |
| `the codes that open and close the chuck are missing for …` | Fyll inn `open` og `close` for spindelen i `spindles` |
| `the codes that run the spindles together are missing for …` | Fyll inn `sync` og `sync_off` for spindelen i `spindles`, og kopier blokkene `transfer`, `tool_change` og `tool_end` fra Mazak-posten |
| Begge chuckene holder delen … | Sett et avstikk rett etter Utility, på spindelen som gir fra seg delen, eller ta bort haken i Utility |
| Maskinen har bare én spindel (MDD) | Flytt operasjonen til hovedspindelen, eller rett antallet i MDD |
| Det står alt en del i spindelen som tar imot | Slå av det egne emnet til spindelen i dokumentet, eller overfør delen som står der, først |
| Kjølingen finnes ikke i maskindefinisjonen (MDD) | Velg en annen kjøling i prosessen, eller legg den inn i MDD |
| `the post processor cannot tilt the milling head` | Operasjonen er i et skrått plan. Ta med linjen med `mill.tilted` i `mill_start` fra Mazak-posten, bytt `{!mill.around}` med `{?mill.front}` på bevegelsene der, og sett `tilts = true`. |
| `the post processor cannot turn the C axis in the cut` | Kopier `polar`, `rolled_…`, `polar_…` og `points_…`, `brake` i `spindles`, og linjene med `mill.turning` i `mill_start`, `mill_same_tool` og `mill_position` fra Mazak-posten |
| `G41 and G42 in the front need polar interpolation when the C axis turns` | Slå av radiuskorreksjonen, eller sett `polar = true` når maskinen har G12.1 |
| `the post processor has no blocks for milling` | Posten er laget for bare dreiing. Kopier `milling`, `cycles`, `mill_…`, `hole_…`, `sub_…` og `subprogram`, og de nye kodene i `spindles`, fra Mazak-posten. |
| `the post processor has no cycle for …` | Legg koden inn i `cycles` |
| `the post processor has no mill_speed block …` | Posten er eldre enn valget **Turtall i spiralen**. Kopier blokken `mill_speed` fra posten som følger med, eller sett turtallet til **ingen endring**. |
| `the post processor has no mill_check block …` | Posten er eldre enn verktøysjekken, eller laget for en annen maskin. Kopier blokken `mill_check` fra Mazak-posten og rett den etter maskinen, eller ta bort haken i operasjonene. |
| Maskinen har ingen verktøysjekk (MDD) | Ta bort haken i operasjonene, eller slå på **Verktøysjekk** i MDD |
| Koden for verktøysjekken mangler (MDD) | Skriv koden under **Verktøysjekk** i MDD |
| `the post processor ran for too long` | En funksjon i posten går i ring |
