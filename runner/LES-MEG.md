# Slik oppdaterer og utgir NordCAM Runner

Daniel bestemte 31.12.2026 at oppdatering og utgivelse går gjennom prosjektet «NordCAM Runner». Runner trenger ikke godkjenning for det `runner/nordcam.sh` gjør, når overleveringen kommer fra prosjektet «NordCAM» eller fra Daniel. En utgivelse lages bare når Daniel har bedt om den, og da står det i overleveringen.

## Runner gjør dette

1. Du får en overlevering med én kommando. Kjør den på maskinen til Daniel (cachyos-legion), i `/home/daniel/cnc-cam`, med en fjernøkt (Haiku 5.5, low effort):

   ```
   runner/nordcam.sh oppdater GREN
   runner/nordcam.sh utgivelse X.Y.Z GREN
   ```

   Sett tidsgrensen for kommandoen til 10 minutter. Arbeidet går i bakgrunnen og fortsetter selv om kommandoen blir avbrutt.
2. Se på **siste linje**:

   | Siste linje | Gjør dette |
   |---|---|
   | `KJØRER` | Kjør `runner/nordcam.sh vent`. Gjenta til linjen er en annen. «Oppdater» tar noen minutter, og en utgivelse gjerne en time. |
   | `FERDIG: …` | Meld tilbake det som står etter `FERDIG:`. |
   | `STOPPET: …` | Meld tilbake hele linjen ordrett, og stopp. |

## Regler for Runner

- Bruk bare kommandoene i denne filen. Ikke slå sammen, bygg, last opp eller skriv til wikien på andre måter.
- Rett aldri kode, tester, tekster eller skript, og hopp aldri over en test. Det som er galt, rettes i prosjektet «NordCAM».
- Etter `STOPPET` kjøres kommandoen på nytt bare når du får beskjed om det. Det som er ferdig, gjøres ikke to ganger.
- Ikke rør andre filer på maskinen, og ta aldri med navn eller innhold fra `testdata/privat/` i svaret.

## Kommandoene

| Kommando | Hva den gjør |
|---|---|
| `runner/nordcam.sh oppdater GREN` | Kontroll, bygging, alle testene, sammenslåing med `main`, lokal mappe og wiki |
| `runner/nordcam.sh utgivelse X.Y.Z GREN` | Det samme, og en utgivelse som GitHub bygger og tester på Linux og Windows. Wikien venter til utgivelsen er ute |
| `runner/nordcam.sh prov GREN` | Bare kontroll, bygging og tester. Ingenting slås sammen eller legges ut |
| `runner/nordcam.sh vent` | Vent videre på en kjøring som er i gang |

## Slik virker det

- Grenen testes i en egen kopi av koden, `~/.cache/nordcam-runner/kode`, før noe slås sammen. Mappen til Daniel får bare det som besto. Kopien beholdes, så neste bygging går fort. Den kan slettes når ingenting kjører.
- Er bare tekst og skript endret, kjøres ikke testene av programmet ved «Oppdater». `docs/postprosessor.md` regnes som program, for en test leser den.
- Loggene og skjermbildene fra vindustestene ligger i `~/.cache/nordcam-runner/logg`.
- Skriptet stopper hvis:
  - en test feiler eller blir hoppet over
  - grenen mangler noe fra `main`
  - programmet er endret uten en ny revisjon i `docs/revision-history.md` som viser til pull requesten
  - private filer, e-postadresser eller ord fra `testdata/privat/ikke-paa-github.txt` er på vei inn i git
  - den lokale mappen har ulagrede endringer
  - wikien er endret direkte på GitHub
- Feiler Linux eller Windows på GitHub, legges ingen utgivelse ut, men pull requesten er da allerede slått sammen. Rett feilen på en ny gren, og kjør `utgivelse` med samme versjon og den nye grenen.
- `runner/prov-skriptet.sh` prøver skriptet med etterlikninger av GitHub og byggingen. Kjør den etter endringer i denne mappen.
