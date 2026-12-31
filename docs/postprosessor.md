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
| `{X}` `{Z}` `{F}` | Bokstav og verdi, skrives alltid | `X52.4` |
| `{x}` `{z}` `{f}` | Bokstav og verdi, bare når verdien er endret | `X52.4` eller ingenting |
| `{G0}` til `{G3}` | Koden, bare når den ikke alt er aktiv | `G0` |
| `{navn?tekst}` | Teksten skrives bare når verdien er satt | |
| `{?navn}` først på linjen | Linjen skrives bare når verdien er satt. 0 og tom tekst teller som ikke satt. | `{?css}G96S{speed}` |
| `{!navn}` først på linjen | Linjen skrives bare når verdien *ikke* er satt | `{!css}G97S{rpm}` |

- Punktum går inn i en verdi: `{spindle.wcs}`, `{thread.depth}`, `{job.length}`.
- En linje som ender opp tom, blir borte. En linje som er tom i malen, blir stående.
- Skriver du et navn som ikke finnes, stopper posten med feilmelding i stedet for å skrive feil kode.

## Innstillinger i posten

| Navn | Betydning |
|---|---|
| `name` | Navnet på maskinen |
| `extension` | Filendelsen, `EIA` |
| `line_ending` | Linjeskift. `"\r\n"` for Mazak. |
| `decimals` | Største antall desimaler i millimeter |
| `decimals_inch` | Største antall desimaler i tommer. 5, så matingen blir nøyaktig nok. Ikke prøvd på maskinen. |
| `home` | Vanlig hjemposisjon, `x` og `z` i maskinkoordinater, alltid i millimeter. Brukes når dokumentet ikke har en egen. |
| `spindles` | Kodene for hver spindel. Den første er hovedspindelen, den andre er andre spindel. |
| `titles` | Navnet hver prosess får i programmet |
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
| `spindle.sync` | Begge spindlene roterer sammen, og denne styrer | M511 | M512 |
| `spindle.sync_off` | Spindlene roterer hver for seg igjen | M513 | M513 |

## Blokkene, og når de skrives

| Blokk | Når |
|---|---|
| `program_start` | Én gang først i programmet |
| `tool_change` | Når operasjonen har et annet verktøy, en annen spindel eller en annen dreieretning enn den forrige |
| `same_tool` | Når operasjonen fortsetter med samme verktøy rett etter den forrige |
| `move` | For hver bevegelse. Uten denne blokken skriver NordCAM G0, G1, G2, G3 og G32 selv. Må være en funksjon, se under. |
| `thread_cycle` | Én gang for hver inngang når gjengesyklusen er valgt. Uten blokken skrives gjengen med G32. |
| `tool_end` | Etter siste operasjon med verktøyet |
| `transfer` | For en overføring mellom spindlene (Utility) |
| `code` | For «Legg til G-kode» |
| `program_end` | Én gang sist i programmet |

Rekkefølgen for en operasjon er: tekst før operasjonen, `tool_change` eller `same_tool`, bevegelsene, `tool_end`, tekst etter operasjonen, og til slutt stoppkoden når den er valgt under operasjonsdata. Tilkjøringen til første punkt ligger i `tool_change` og `same_tool`: først Z, så X.

Etter `code`, `transfer` og egen tekst skrives alle modale verdier på nytt, for posten vet ikke hva som er endret.

## Verdier

### Om programmet

Brukes slik i `program_start` og `program_end`. I de andre blokkene står `job.` foran, for eksempel `{job.length}`.

| Navn | Betydning |
|---|---|
| `name` | Navnet på delen, slik det er skrevet |
| `title` | Navnet i store bokstaver, uten parenteser |
| `number` | Programnummer |
| `part_comment` | Kommentaren fra dokumentet, én linje i parentes for hver linje |
| `length` | Lengden på delen |
| `inch` | Dokumentet er i tommer |
| `scale` | Det en millimeter er i enheten til programmet: 1, eller 1/25,4 i tommer |
| `machine` | Navnet på maskinen i MDD |
| `spindles` | Antall spindler i MDD, 1 eller 2 |
| `spindle_distance` | Avstanden mellom spindelnesene i MDD |
| `setup` | Ferdige kommentarlinjer med chuck og bakker for hver spindel som er slått på |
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
| `index` | Nummer på operasjonen i programmet |
| `sequence` | Løpenummer for verktøyskift, brukes etter N |
| `process` | `rough`, `contour`, `groove`, `thread`, `drill`, `cutoff`, `code` eller `transfer` |
| `title` | Navnet på prosessen fra `titles` |
| `approach` | `outside`, `inside` eller `face`. Stikking på plan er `groove` med `face`. |
| `comment` | Kommentaren til operasjonen, tom når kommentarer er slått av under Innstillinger |
| `code` | Teksten i «Legg til G-kode» |
| `text_before` `text_after` | Egne linjer før og etter operasjonen. NordCAM skriver dem selv. |
| `stop` | 0 ingen, 1 valgfri stopp, 2 programstopp. NordCAM skriver koden selv. |
| `sub` | Operasjonen er på andre spindel |
| `spindle` | Kodene for spindelen til operasjonen, se tabellen over |
| `turn` | Startkoden for riktig dreieretning, `spindle.cw` eller `spindle.ccw` |
| `ccw` | Verktøyet skal ha spindelen mot klokken |

### Verktøy, fart og mating

| Navn | Betydning |
|---|---|
| `tool` | Verktøynummer |
| `suffix` | Suffiks på verktøyet, 01 i T001.01 |
| `tool_name` | Navnet på verktøyet |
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
| `same_tool` | Verktøyet er det samme som i operasjonen rett før |
| `last_of_tool` | Dette er siste operasjon før verktøyskift |
| `stop_spindle` | Spindelen skal stoppes, fordi neste operasjon ikke bruker den samme veien |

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

### Bevegelser

En funksjon kan gå gjennom `moves`. Hver bevegelse har:

| Navn | Betydning |
|---|---|
| `move.kind` | `rapid`, `feed`, `arc` eller `thread` |
| `move.x` `move.z` | Sluttpunktet. X er diameter. |
| `move.f` | Mating |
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

## Hva som kommer fra MDD, dokumentet og operasjonen

| Sted | Verdier |
|---|---|
| **MDD** | Navn, antall spindler, avstand, chuckene maskinen har, kjølekodene |
| **Dokument** | Enhet, delnavn, programnummer, kommentar, emne og dellengde for hver spindel, chuck og bakker for hver spindel, hjemposisjon |
| **Operasjon** | Verktøy, fart, mating, kjøling, spindel, gjenger, overføring, egne linjer og stopp |
| **Posten** | Alle M- og G-koder bortsett fra kjøling, vanlig hjemposisjon, rekkefølgen i programmet |

## Kodene i Mazak-posten

| Kode | Betydning |
|---|---|
| G0, G1, G2, G3, G32 | Ilgang, rett linje, bue med og mot klokken, gjengekutt |
| G18 | ZX-planet |
| G20, G21 | Tommer og millimeter |
| G90, G91 | Absolutte og inkrementelle mål |
| G31 | Bevegelse som stopper på signal, brukes til pressing |
| G40, G49, G69, G80 | Slår av radiuskorreksjon, lengdekorreksjon, koordinatdreining og borsyklus |
| G53 | Maskinkoordinater, gjelder bare linjen den står på |
| G54, G55 | Nullpunkt for hoved- og andre spindel |
| G92 | Turtallsgrense |
| G94, G95 | Mating per minutt og per omdreining |
| G96, G97 | Konstant skjærefart på og av |
| G10.9 | X som diameter (X1.) |
| G276 | Gjengesyklus. Går tilbake til X-en der den startet. |
| H | Verktøydata for lengden, samme nummer som verktøyet |
| M0, M1 | Programstopp og valgfri stopp |
| M6, T | Verktøyskift. `T001.01T7M6` skifter til 1 og gjør klar 7. |
| M30 | Slutt på programmet |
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

Kjølekodene (M8, M9, M51, M131 og M100 til M106) står i MDD, ikke i posten.

## Kodene i Fanuc-posten

Posten er for en vanlig fres med tre akser. Foreløpig skriver den starten, egen G-kode og slutten av programmet. Fresingen kommer i neste versjoner. Kodene er de vanlige, men M-koder og verktøyskift varierer fra maskin til maskin. Den er ikke prøvd på noen maskin.

| Kode | Betydning |
|---|---|
| `%` og O-nummer | Start og slutt på filen, og programnummeret med minst fire siffer |
| G17 | XY-planet |
| G20, G21 | Tommer og millimeter |
| G40, G49, G80 | Slår av radiuskorreksjon, lengdekorreksjon og borsyklus |
| G90, G91 | Absolutte og inkrementelle mål |
| G94 | Mating per minutt |
| G28 | Til referansepunktet. Skrives alltid med G91: uten den går Z først til nullpunktet på delen. |
| G54 | Nullpunktet på delen |
| M3, M4, M5 | Spindel med og mot klokken, og stopp |
| M9 | Kjøling av |
| M30 | Slutt på programmet |

## Feilmeldinger

| Melding | Hva du gjør |
|---|---|
| `unknown name {…}` | En mal bruker et navn som ikke finnes. Sammenlign med tabellene over. |
| `the post processor has no transfer block` | Posten er eldre enn Utility. Kopier blokken `transfer`, og `open` og `close` for spindlene, fra Mazak-posten. |
| `the codes that open and close the chuck are missing for …` | Fyll inn `open` og `close` for spindelen i `spindles` |
| `the codes that run the spindles together are missing for …` | Fyll inn `sync` og `sync_off` for spindelen i `spindles`, og kopier blokkene `transfer`, `tool_change` og `tool_end` fra Mazak-posten |
| Begge chuckene holder delen … | Sett et avstikk rett etter Utility, på spindelen som gir fra seg delen, eller ta bort haken i Utility |
| Maskinen har bare én spindel (MDD) | Flytt operasjonen til hovedspindelen, eller rett antallet i MDD |
| Det står alt en del i spindelen som tar imot | Slå av det egne emnet til spindelen i dokumentet, eller overfør delen som står der, først |
| Kjølingen finnes ikke i maskindefinisjonen (MDD) | Velg en annen kjøling i prosessen, eller legg den inn i MDD |
| `the post processor ran for too long` | En funksjon i posten går i ring |
