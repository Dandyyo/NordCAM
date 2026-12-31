# NordCAM

CAM-system for dreiing på Mazak Integrex i-450H S, til eget bruk. Brukeren er maskinist.

## Arbeidsregler
- Svar alltid på norsk. Kode og kommentarer er på engelsk. Grensesnittet er på norsk og engelsk: engelsk står i koden, norsk i `i18n/nordcam_nb.ts`.
- Programmet skal virke like bra på Linux og Windows. Dreiing først.
- Brukerens egne NC-programmer og modeller skal aldri inn i git. De ligger i `testdata/privat/`, som git ignorerer. Maskinmanualer, standarder og kataloger skal heller ikke inn.
- Se etter private filer og navn før opplasting. Commits bruker noreply-adressen til GitHub, aldri e-posten.
- Arbeidet skjer på egne grener og går inn i `main` med pull request når alle testene består.
- Navnet på CAM-programmet som arbeidsmåten bygger på, skal ikke stå noe sted på GitHub: ikke i filer, commits, grener, pull requests eller utgivelser. Notatene og kildene bak arbeidsmåten er private og ligger i `privat/` i prosjektfilene (`/mnt/project-files/privat/`). Slå opp der før arbeidsmåten endres.
- Består alle testene på Linux (kjernetestene og vindustestene, i skyøkten eller på PC-en) og endringen er trygg, slås pull requesten sammen med `main` uten å spørre. Spør ved tvil. (Bestemt av brukeren 2026-12-30.)
- GitHub bygger og tester bare når en ny versjon gis ut, ikke for hver pull request. Ikke vent på GitHub før sammenslåing. (Bestemt av brukeren 2026-12-31.)
- Etter hver sammenslåing oppdateres mappen på PC-en til brukeren: hent `main` (bare fast-forward), bygg, og kjør kjernetestene og alle vindustestene der. De private testene kan bare kjøres der. Ingenting lokalt slettes eller overskrives.
- Nye utgivelser lages bare når brukeren ber om det. Se «Utgivelse» nederst.
- Kjør alle testene før noe lagres i git. Se på skjermbilder av vinduet og simuleringen før du sier at de er riktige.
- Hver pull request som endrer programmet, verktøybanene eller posten, får en ny revisjon øverst i `docs/revision-history.md`, på engelsk og i samme pull request. Reglene står nederst i filen.
- Si fra når noe er anslått eller ikke prøvd. NC-koden er ikke prøvd på maskinen: be om tørrkjøring når den endres.

## Mapper
- `src/core/` – geometri, verktøy, verktøybaner, simulering og post. Uten Qt og Open CASCADE.
- `src/cad/` – modeller, STEP/STL og 3D-nett (Open CASCADE).
- `src/app/` – vinduet (Qt Widgets). Verktøydialogen er `tool_ui.cpp`, prosessdialogen `dialogs.cpp`, bakkedialogen `chuck_ui.cpp`, og vinduet for å tegne bakker `jaw_ui.cpp`.
- `posts/` – postprosessorene.
- `mdd/` – maskindefinisjonene (MDD). Bygget kopierer dem til mappen ved siden av programmet, men aldri over en som ligger der.
- `jaws/` – eksempler på tegnede bakker (`.ncamjaw`). Kopieres på samme måte som MDD.
- `resources/` – temaet, ikonene og skriftene som bygges inn i programmet.
- `tools/` – skript for oppsett, vindustester og pakking (`tools/pakke`).
- `docs/brukerveiledning.md` – hvordan programmet brukes, på norsk. Oppdater den når noe virker annerledes. `README.md` er oversikten, på engelsk.
- `docs/grensesnitt.md` – farger, ikoner og utseende. Les den før vinduet endres.
- `docs/postprosessor.md` – alle funksjoner, verdier og koder i posten. Oppdater den i samme endring som posten; en test sier fra når noe mangler.
- `docs/revision-history.md` – revisjonshistorikken på engelsk, fra første versjon til nå.

## Grunnregler i koden
- Punkter er `Point{z, x}` der x er **radius**. Z0 er den ferdige fronten, og delen ligger i negativ Z.
- `State` endres bare gjennom `Document::edit(navn, funksjon)`, som gir ett angresteg.
- Verktøybaner regnes i bakgrunnen. Tester venter med `waitForPaths()`.
- Farger til vinduet kommer fra `theme()` og `resources/theme.qss`, ikke fra faste farger eller `setStyleSheet` i koden.
- Ikke bruk navnene `near` og `far` på variabler i `src/app/`: Windows har dem som makroer.
- Gjengeskjær programmeres til spissen midt på tannen. G276 går tilbake til X-en der den startet, så starten må være klar av emnet.

## Kommandoer
```
cmake --preset release && cmake --build --preset release
ctest --test-dir build/release -j8
build/release/src/app/nordcam
```
Vindustestene kjøres på skjulte skjermer, flere samtidig, og skjermbildene havner i `build/bilder/<tema>`:
```
tools/vindustest.sh                      # alle, mørkt tema
tools/vindustest.sh -t light toolDialog  # én test, lyst tema
```
Mangler pakkene (for eksempel i en skyøkt), lager `tools/oppsett.sh` byggemiljøet. Kjør så `source ~/.nordcam-miljo/aktiver` i hvert nytt skall.
GitHub bygger og tester på Linux og Windows bare når `.github/workflows/bygg.yml` startes for hånd, til vanlig ved utgivelse. Windows prøves ikke ellers, så feil der kan dukke opp først da. Uten `release` tester den bare, også på en gren: `gh api -X POST repos/dandyyo/nordcam/actions/workflows/bygg.yml/dispatches -f ref=<gren>`.
Nye tekster i vinduet hentes med `lupdate src/app -ts i18n/nordcam_nb.ts` og oversettes i filen (`/usr/lib/qt6/bin/lupdate` på Arch).

## Utgivelse
Bare når brukeren ber om det:
1. Sett `VERSION` i `CMakeLists.txt`, og få det inn i `main`.
2. Kjør `Bygg og test` på `main` med `release` slått på (`gh api -X POST repos/dandyyo/nordcam/actions/workflows/bygg.yml/dispatches -f ref=main -F 'inputs[release]=true'`). Den tester, pakker med `tools/pakke.cmake` og legger zip-filene for Linux og Windows ut som `v<VERSION>`. Feiler Linux eller Windows, blir ingenting lagt ut: rett feilen i `main` og kjør på nytt.
