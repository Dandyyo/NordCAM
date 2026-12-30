# NordCAM

CAM-system for dreiing på Mazak Integrex i-450H S, til eget bruk. Arbeidsmåten følger GibbsCAM. Brukeren er maskinist.

## Arbeidsregler
- Svar alltid på norsk. Kode og kommentarer er på engelsk. Grensesnittet er på norsk og engelsk: engelsk står i koden, norsk i `i18n/nordcam_nb.ts`.
- Programmet skal virke like bra på Linux og Windows. Dreiing først.
- Brukerens egne NC-programmer og modeller skal aldri inn i git. De ligger i `testdata/privat/`, som git ignorerer. Maskinmanualer, standarder og kataloger skal heller ikke inn.
- Se etter private filer og navn før opplasting. Commits bruker noreply-adressen til GitHub, aldri e-posten.
- Hold `main` urørt til brukeren sier noe annet. Arbeidet skjer på `feat/gibbscam-arbeidsmate`.
- Kjør alle testene før noe lagres i git. Se på skjermbilder av vinduet og simuleringen før du sier at de er riktige.
- Si fra når noe er anslått eller ikke prøvd. NC-koden er ikke prøvd på maskinen: be om tørrkjøring når den endres.

## Mapper
- `src/core/` – geometri, verktøy, verktøybaner, simulering og post. Uten Qt og Open CASCADE.
- `src/cad/` – modeller, STEP/STL og 3D-nett (Open CASCADE).
- `src/app/` – vinduet (Qt Widgets). Verktøydialogen er `tool_ui.cpp`, prosessdialogen `dialogs.cpp`, bakkedialogen `chuck_ui.cpp`.
- `posts/` – postprosessorene.
- `docs/postprosessor.md` – alle funksjoner, verdier og koder i posten. Oppdater den i samme endring som posten; en test sier fra når noe mangler.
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
- Gjengeskjær programmeres til spissen midt på tannen. G276 går tilbake til X-en der den startet, så starten må være klar av emnet.

## Kommandoer
```
cmake --preset release && cmake --build --preset release
ctest --test-dir build/release -j8
build/release/src/app/nordcam
```
Vindustestene trenger skjerm. Uten skjerm kjøres de slik, og `NORDCAM_SHOTS` lagrer skjermbilder i en mappe som finnes fra før:
```
cd build/release && QT_QPA_PLATFORM=xcb NORDCAM_SHOTS=/tmp/bilder xvfb-run -a -s "-screen 0 1440x900x24" src/app/nordcam_app_tests
```
Nye tekster i vinduet hentes med `lupdate src/app -ts i18n/nordcam_nb.ts` og oversettes i filen (`/usr/lib/qt6/bin/lupdate` på Arch).
