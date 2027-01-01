# NordCAM

CAM-system for dreiing på Mazak Integrex i-450H S, til eget bruk. Brukeren er maskinist.

**Er du i prosjektet «NordCAM Runner»: følg bare `runner/LES-MEG.md`.** Resten av denne filen gjelder prosjektet «NordCAM».

## Arbeidsregler
- Svar alltid på norsk. Kode og kommentarer er på engelsk. Grensesnittet er på norsk og engelsk: engelsk står i koden, norsk i `i18n/nordcam_nb.ts`.
- Programmet skal virke like bra på Linux og Windows. Dreiing først.
- Brukerens egne NC-programmer og modeller skal aldri inn i git. De ligger i `testdata/privat/`, som git ignorerer. Maskinmanualer, standarder og kataloger skal heller ikke inn.
- Se etter private filer og navn før opplasting. Commits bruker noreply-adressen til GitHub, aldri e-posten.
- Arbeidet skjer på egne grener og går inn i `main` med pull request. «NordCAM Runner» slår sammen, oppdaterer wikien og mappen på PC-en, og lager utgivelser (bestemt av brukeren 2026-12-31). Se «Overlevering til Runner». Ikke gjør det selv.
- Navnet på CAM-programmet som arbeidsmåten bygger på, skal ikke stå noe sted på GitHub: ikke i filer, commits, grener, pull requests eller utgivelser. Notatene og kildene bak arbeidsmåten er private og ligger i `privat/` i prosjektfilene (`/mnt/project-files/privat/`). Slå opp der før arbeidsmåten endres.
- Er endringen trygg, overleveres den uten å spørre. Spør ved tvil. (Bestemt av brukeren 2026-12-30.)
- GitHub bygger og tester bare når en ny versjon gis ut, ikke for hver pull request. (Bestemt av brukeren 2026-12-31.)
- De private testene kan bare kjøres på PC-en. Runner kjører dem sammen med alle de andre før sammenslåing.
- Nye utgivelser lages bare når brukeren ber om det.
- Kjør alle testene før noe lagres i git. Se på skjermbilder av vinduet og simuleringen før du sier at de er riktige.
- Hver pull request som endrer programmet, verktøybanene eller posten, får en ny revisjon øverst i `docs/revision-history.md`, på engelsk og i samme pull request. Reglene står nederst i filen.
- Si fra når noe er anslått eller ikke prøvd. NC-koden er ikke prøvd på maskinen: be om tørrkjøring når den endres.

## Mapper
- `src/core/` – geometri, verktøy, verktøybaner, simulering og post. Uten Qt og Open CASCADE. `simulate.cpp` bestemmer hvilke operasjoner som regnes på nytt, og `results_file.cpp` pakker banene som lagres i `.ncam`. Får `OperationResult` eller `Operation` et nytt felt, må det også inn der.
- `src/cad/` – modeller, STEP/STL og 3D-nett (Open CASCADE).
- `src/app/` – vinduet (Qt Widgets). Verktøydialogen er `tool_ui.cpp`, prosessdialogen `dialogs.cpp`, inn- og utkjøringen `way_ui.cpp`, bakkedialogen `chuck_ui.cpp`, og vinduet for å tegne bakker `jaw_ui.cpp`. Bildene med mål er `measure_picture.cpp` (felles), `tool_ui.cpp` og `turn_picture.cpp`. Valg med musen er `viewer_pick.cpp` og `pick_ui.cpp`, og gjenkjenningen av hull, lommer og konturer er `src/cad/pick.cpp`. Posten i vinduet er `post_ui.cpp`, det den husker om programmene `posted.cpp`, og autolagring og tidligere versjoner `part_files.cpp`. Tallene og tastene i simuleringen er `sim_ui.cpp`.
- `posts/` – postprosessorene.
- `mdd/` – maskindefinisjonene (MDD). Bygget kopierer dem til mappen ved siden av programmet, men aldri over en som ligger der.
- `jaws/` – eksempler på tegnede bakker (`.ncamjaw`). Kopieres på samme måte som MDD.
- `resources/` – temaet, ikonene og skriftene som bygges inn i programmet.
- `runner/` – skriptet som tester, slår sammen og gir ut (`nordcam.sh`), og reglene for Runner. Kjør `runner/prov-skriptet.sh` etter endring der.
- `tools/` – skript for oppsett, vindustester og pakking (`tools/pakke`).
- `docs/brukerveiledning.md` – hvordan programmet brukes, på norsk. Oppdater den når noe virker annerledes. `README.md` er oversikten, på engelsk.
- `docs/wiki/` – kilden til wikien på GitHub, på engelsk. Oppdater den i samme pull request når noe virker annerledes. Endre den her, ikke på nettsiden. Runner legger den ut. Wikien er bare på engelsk, har alle funksjonene og hvordan de brukes, og viser ikke til de norske dokumentene (bestemt av brukeren 2027-01-01). `Post-reference.md` har det samme som `docs/postprosessor.md`, og endres sammen med den. Nye sider skal også inn i `_Sidebar.md` og `Home.md`. Bildene tas med programmet på engelsk: `NORDCAM_LANG=en tools/vindustest.sh`.
- `docs/grensesnitt.md` – farger, ikoner og utseende. Les den før vinduet endres.
- `docs/postprosessor.md` – alle funksjoner, verdier og koder i posten. Oppdater den i samme endring som posten; en test sier fra når noe mangler.
- `docs/revision-history.md` – revisjonshistorikken på engelsk, fra første versjon til nå.

## Grunnregler i koden
- Punkter er `Point{z, x}` der x er **radius**. Z0 er den ferdige fronten, og delen ligger i negativ Z.
- `State` endres bare gjennom `Document::edit(navn, funksjon)`, som gir ett angresteg.
- Verktøybaner regnes i bakgrunnen. Tester venter med `waitForPaths()`.
- Farger til vinduet kommer fra `theme()` og `resources/theme.qss`, ikke fra faste farger eller `setStyleSheet` i koden.
- Ikke bruk navnene `near` og `far` på variabler i `src/app/` eller i hodefilene (`.hpp`) i `src/core/` og `src/cad/`: Windows har dem som makroer, og det merkes ikke på Linux.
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
tools/vindustest.sh -p 10                # med teksten like stor som på PC-en (KDE, 10 punkt)
```
Mangler pakkene (for eksempel i en skyøkt), lager `tools/oppsett.sh` byggemiljøet. Kjør så `source ~/.nordcam-miljo/aktiver` i hvert nytt skall.
GitHub bygger og tester på Linux og Windows bare når `.github/workflows/bygg.yml` startes. Runner starter den ved utgivelse, med `release` slått på. Windows prøves ikke ellers, så feil der kan dukke opp først da. Uten `release` tester den bare, også på en gren: `gh api -X POST repos/dandyyo/nordcam/actions/workflows/bygg.yml/dispatches -f ref=<gren>`.
Nye tekster i vinduet hentes med `lupdate src/app -ts i18n/nordcam_nb.ts` og oversettes i filen (`/usr/lib/qt6/bin/lupdate` på Arch).

## Overlevering til Runner
Runner går på en liten modell og retter ingenting, så alt må være klart på grenen først:
1. Kode, nye tester og tekstene som gjelder: `docs/revision-history.md`, `docs/wiki/`, `docs/brukerveiledning.md`, `docs/postprosessor.md` og `README.md`.
2. Bare ved utgivelse, når brukeren har bedt om den: sett `VERSION` i `CMakeLists.txt`, se over `tools/pakke/utgivelse.md`, og rett det README og wikien sier om hva den siste utgivelsen har.
3. Alle testene består, det nyeste fra `main` er hentet inn, grenen er pushet, og pull requesten er åpen. Ikke slå den sammen selv.
4. Meld fra til koordinatoren, som sender dette videre til «NordCAM Runner»:
   > Klar for Runner. Gren: `GREN`. Pull request: NR. Kjør på maskinen til Daniel, i `/home/daniel/cnc-cam`: `runner/nordcam.sh oppdater GREN`. Følg `runner/LES-MEG.md`.

   Ved utgivelse er kommandoen `runner/nordcam.sh utgivelse X.Y.Z GREN`, og meldingen sier at Daniel har bedt om utgivelsen.
5. Melder Runner `STOPPET`, rettes feilen her på samme gren, og overleveringen sendes på nytt. Er pull requesten alt slått sammen, trengs en ny gren. Melder den `FERDIG`, si fra til brukeren.

GitHub tester på Windows bare ved utgivelse. Feiler det der, legges ingenting ut: rett feilen på en ny gren og overlever den med samme versjon.
