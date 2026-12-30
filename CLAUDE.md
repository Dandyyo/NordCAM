# NordCAM

CAM-system for dreiing på Mazak Integrex i-450H S, til eget bruk. Arbeidsmåten følger GibbsCAM. Brukeren er maskinist.

## Arbeidsregler
- Svar alltid på norsk. Kode og kommentarer er på engelsk. Grensesnittet er på norsk og engelsk: engelsk står i koden, norsk i `i18n/nordcam_nb.ts`.
- Programmet skal virke like bra på Linux og Windows. Dreiing først.
- Brukerens egne NC-programmer og modeller skal aldri inn i git. De ligger i `testdata/privat/`, som git ignorerer. Maskinmanualer, standarder og kataloger skal heller ikke inn.
- Se etter private filer og navn før opplasting. Commits bruker noreply-adressen til GitHub, aldri e-posten.
- Hold `main` urørt til brukeren sier noe annet. Arbeidet skjer på `feat/gibbscam-arbeidsmate`.
- Kjør alle testene før noe lagres i git. Se på skjermbilder av vinduet og simuleringen før du sier at de er riktige.
- Hver pull request som endrer programmet, verktøybanene eller posten, får en ny revisjon øverst i `docs/revision-history.md`, på engelsk og i samme pull request. Reglene står nederst i filen.
- Si fra når noe er anslått eller ikke prøvd. NC-koden er ikke prøvd på maskinen: be om tørrkjøring når den endres.

## Mapper
- `src/core/` – geometri, verktøy, verktøybaner, simulering og post. Uten Qt og Open CASCADE.
- `src/cad/` – modeller, STEP/STL og 3D-nett (Open CASCADE).
- `src/app/` – vinduet (Qt Widgets). Verktøydialogen er `tool_ui.cpp`, prosessdialogen `dialogs.cpp`, bakkedialogen `chuck_ui.cpp`.
- `posts/` – postprosessorene.
- `resources/` – temaet, ikonene og skriftene som bygges inn i programmet.
- `tools/` – skript for oppsett og vindustester.
- `docs/brukerveiledning.md` – hvordan programmet brukes, på norsk. Oppdater den når noe virker annerledes. `README.md` er oversikten, på engelsk.
- `docs/grensesnitt.md` – farger, ikoner og utseende. Les den før vinduet endres.
- `docs/postprosessor.md` – alle funksjoner, verdier og koder i posten. Oppdater den i samme endring som posten; en test sier fra når noe mangler.
- `docs/revision-history.md` – revisjonshistorikken på engelsk, fra første versjon til nå.
- `docs/cam-forskningsrapport.md` – forskningen bak valgene.
- `docs/gibbscam-arbeidsmate.md` – hvordan GibbsCAM legger operasjoner på geometri og modeller, og hvor det finnes i koden.

## GibbsCAM-kilder
Slå opp her før arbeidsmåten endres:
- Getting Started: https://www.scribd.com/document/951947820/04-Getting-Started
- Geometry Creation: https://www.scribd.com/document/951947818/05-Geometry-Creation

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
GitHub bygger og tester hver pull request på Linux og Windows (`.github/workflows/bygg.yml`).
Nye tekster i vinduet hentes med `lupdate src/app -ts i18n/nordcam_nb.ts` og oversettes i filen (`/usr/lib/qt6/bin/lupdate` på Arch).
