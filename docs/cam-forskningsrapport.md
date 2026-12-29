# CNC CAM-system etter modell av GibbsCAM: forskningsrapport

29. desember 2026. Ingenting er bygget ennå. Dette er grunnlaget for å bestemme hva som skal bygges.

Merking: **[K]** = bekreftet i kilde, **[M]** = målt på din maskin, **[V]** = min faglige vurdering.

## 1. Konklusjon

**Språk: C++ (C++20 eller nyere).** Lua brukes til postprosessorer (rapporten anbefalte først Python; Lua er enklere å bygge inn og sperre inne, og likt på Linux og Windows). CUDA er en valgfri akselerator, ikke et krav.

| Del | Valg |
|---|---|
| Kjerne og verktøybaner | C++ |
| Parallellisering | oneTBB (CPU), SIMD via kompilator |
| CAD-kjerne (STEP, solider) | Open CASCADE (OCCT) 8.0.x |
| 2D-offset og boolske operasjoner | Clipper2 |
| Mesh-boolske operasjoner | Manifold |
| Materialsimulering | Egen tri-dexel-motor |
| Brukergrensesnitt | Qt 6 |
| 3D-visning | OCCTs egen viser først |
| Postprosessorer | Lua i en innebygd, avgrenset tolk |
| Bygg | CMake, Ninja, vcpkg |

**Fast krav: programmet skal fungere like bra på Linux og Windows.** Se kapittel 6.

Tre funn avgjør valget:

1. **Farten skiller ikke C++ og Rust. Bibliotekene gjør det.** Den modne, åpne CAD-kjernen er skrevet i C++.
2. **CPU-en din er nesten like rask som GPU-en** i den enkle simuleringstesten jeg kjørte. Vi bør derfor bygge CPU-versjonen først.
3. **Den største risikoen er omfang og korrekthet**, ikke regnekraft. En feil verktøybane kan ødelegge en maskin.

## 2. Hva GibbsCAM er

### Arbeidsflyten vi bør kopiere som idé

Manualen beskriver fem steg [K, [Getting Started](https://bu.edu/epic/files/2023/01/04_Getting_Started.pdf)]:

1. Opprett eller åpne en delfil
2. Lag eller endre modellen
3. Lag operasjoner
4. Simuler delen («render»)
5. Postprosesser til G-kode

Begrepene som bærer systemet [K]:

| Begrep | Betydning | Hos oss |
|---|---|---|
| Document Control | Maskin, råemne, klaringer, enheter | `Setup` |
| Workgroup | Lag med geometri | `Layer` |
| Coordinate System | Arbeidsplan for 3+2-akset | `WorkPlane` |
| Tool list | Verktøy som fliser | `ToolLibrary` |
| Process | Oppskrift: verktøy + strategi + parametere | `Process` |
| Operation | Beregnet resultat. Én prosess kan gi flere | `Operation` |
| Machining markers | Start, slutt og side på konturen | `CutRegion` |
| MDD | Maskindefinisjon: akser, grenser, verktøybytte | `MachineDefinition` |

Skillet mellom **prosess** og **operasjon** er det viktigste. Endrer man et verktøy eller et råemne, kan alt beregnes på nytt. Det bør vi bygge som en avhengighetsgraf fra dag én [V].

### Funksjonsomfang

- Fresing i 2, 2,5 og 3 akser, 2-akset dreiing, fleroppgavemaskiner (MTM) og VoluMill er listet som basispakker i en [brosjyre fra 2020](https://br.3dsystems.com/sites/default/files/2020-09/3d-systems-gibbscam-en-letter-web-2020-09-15.pdf). 5-akset, MultiBlade og Porting er tillegg [K].
- [GibbsCAM 2026](https://www.gibbscam.com/en/news/gibbscam-2026-next-generation-engine-redefines-advanced-3d-machining) fikk en helt omskrevet 3D-motor [K].
- [GibbsCAM 2027](https://www.gibbscam.com/whats-new) viser verktøyet direkte på banen, viser råemnet underveis, kan spole simuleringen bakover og håndterer løse materialbiter [K].

Spoling bakover påvirker arkitekturen: simuleringen må lagre kontrollpunkter underveis [V].

### De bygger ikke alt selv

- GibbsCAM leser Parasolid-filer direkte, og søkeresultatene oppgir at de lisensierer Parasolid, ACIS og Granite [K, ikke verifisert i primærkilde].
- [Installasjonsmanualen](https://s3.amazonaws.com/dl.3dsystems.com/binaries/support/downloads/KB+Files/GibbsCAM/02_Installation.pdf) har en opphavsrettsmerknad fra MachineWorks [K].
- [ModuleWorks-teknologi](https://www.moduleworks.com/2018/10/) for geodetisk bearbeiding og avgrading kom inn i 2018 [K].

Full paritet med GibbsCAM er derfor ikke et realistisk første mål. Et smalt og pålitelig system er det [V].

## 3. Programmeringsspråk

| Kriterium | C++ | Rust | C# / Java | Julia / Python |
|---|---|---|---|---|
| Rå CPU-fart | Svært god | Svært god | God | Varierer / svak |
| CAD-kjerner | **OCCT, Parasolid, ACIS** | truck (ung) | Bindinger | Bindinger |
| CAM-biblioteker | **OpenCAMLib, Clipper2, libarea** | Noen porter | Få | Bindinger |
| GPU | **CUDA, Vulkan, SYCL** | Ujevnt | Svakt | Godt for data |
| Minnesikkerhet | Svak | **Svært god** | God | God |
| GUI for tung 3D | **Qt** | Umodent | OK | Uegnet alene |

### Hvorfor ikke Rust?

Rust er det eneste reelle alternativet. Farten er på nivå:

- I NAS-testene var sekvensiell Rust ca. 5,6 % raskere enn C++, mens den parallelle Rust-versjonen var tregere enn C++ med OpenMP [K, [arXiv 2502.15536](https://www.arxiv.org/abs/2502.15536)].
- På GPU lå Rust fra 11 % raskere til 46 % tregere enn CUDA på H100 [K, [arXiv 2608.13759](https://arxiv.org/pdf/2608.13759)].

Økosystemet avgjør:

- CAD-kjernen Fornjot ble [arkivert 19. juni 2026](https://github.com/hannobraun/fornjot) uten å nå målene sine [K].
- [truck](https://github.com/ricosjp/truck) har NURBS, STEP og boolske operasjoner [K], men jeg fant ikke dokumentasjon på at den er moden nok for industriell bruk.

Med Rust måtte vi pakket inn OCCT i et eget C++-lag likevel. Da får vi kompleksiteten til begge språk [V].

**Prisen for C++** er minnefeil og kappløpsfeil. Mottiltak: AddressSanitizer, UBSan og ThreadSanitizer i CI, fuzzing av filimport, ingen rå eierpekere og sterke typer for mm, tommer og grader.

## 4. Måling på din maskin

Ryzen 7 7840HS (16 tråder) mot RTX 4070 Laptop (8 GB). Testen fjerner materiale med en kulefres på et høydekart: 4096 × 4096 celler, 100 000 verktøyposisjoner, 1,46 milliarder celletester.

| Variant | Tid | Mot 1 tråd |
|---|---|---|
| C++, 1 tråd | 229–246 ms | 1× |
| C++, 16 tråder | 27–30 ms | ca. 8× |
| CUDA, bare beregning | ca. 21–30 ms | ca. 8–12× |
| CUDA, med kopiering | ca. 31–41 ms | ca. 6–8× |

Første CUDA-kjøring etter oppstart var tregere (38–63 ms) og er holdt utenfor.

**Hva det betyr**

- CPU-en er rask nok til å være hovedløsningen. GPU-en lønner seg først når data blir liggende på kortet.
- CUDA-koden er enkel og ikke optimalisert. Et bedre GPU-design kan øke forspranget.
- Testen er et høydekart, ikke full tri-dexel med 5-akset bevegelse. Tallene kan ikke overføres direkte dit.

**Funn om nøyaktighet:** Med `-ffast-math` ble én av 16,8 millioner celler feil med 12 enheter, akkurat på kanten av fresen. Med strenge flyttallsregler (`-ffp-contract=off` og `-fmad=false`) ble CPU og GPU helt like, uten merkbart tap av fart. Regel: **aldri `-ffast-math` i geometrikjernen.**

## 5. Algoritmer

### Verktøybaner

| Strategi | Metode | Grunnlag |
|---|---|---|
| Kontur, lomme | Offset av polygoner | Clipper2 |
| Boring | Hullgjenkjenning og sykluser | OCCT-topologi |
| Adaptiv grovfresing | Begrenset inngrep mot gjenværende materiale | Egen, FreeCAD som referanse |
| 3D parallell | Drop-cutter: senk fresen til den treffer modellen | OpenCAMLib som referanse |
| 3D waterline | Push-cutter i konstant Z-høyde | OpenCAMLib som referanse |
| Restfresing | Sammenlign råemnet fra simuleringen med delen | Egen |
| 3+2-akset | 3-akset i rotert arbeidsplan | Egen |
| 5-akset simultan | Flatekontakt, verktøyakse, kollisjonsunngåelse | Egen, sent i løpet |

[OpenCAMLib](https://github.com/aewallin/opencamlib) dekker drop-cutter og waterline under LGPL 2.1, men ikke strategier eller G-kode [K]. [FreeCADs adaptive algoritme](https://github.com/FreeCAD/FreeCAD/blob/main/src/Mod/CAM/libarea/Adaptive.hpp) er C++ under LGPL 2.1+ og bruker Clipper2 [K].

### Materialsimulering

Nyere forskning på rask eller nøyaktig materialfjerning bruker typisk **tri-dexel**: stråler langs X, Y og Z som lagrer hvor materialet begynner og slutter [K, [oversikt i Springer-artikkel](https://link.springer.com/article/10.1007/s00170-021-07001-w)].

Mitt regnestykke for et emne på 200 × 200 × 200 mm, med ett intervall per stråle:

| Oppløsning | Tri-dexel | Tette voksler (1 bit) |
|---|---|---|
| 0,05 mm | ca. 0,4 GB | ca. 8 GB |
| 0,01 mm | ca. 9,6 GB | ca. 1000 GB |

0,01 mm over hele emnet får altså ikke plass i 8 GB grafikkminne. Vi trenger **adaptiv oppløsning**: grovt overalt, fint der brukeren ser eller måler.

GPU-basert strålesporing ga omtrent fem ganger kortere tid for tri-dexel i [et euspen-bidrag fra 2024](https://www.euspen.eu/knowledge-base/ICE24301.pdf) [K]. Det gjør en GPU-versjon interessant senere.

### Nøyaktighet

- `double` i all geometri og alle verktøybaner. `float` bare i visning og dexler.
- Én sentral toleransemodell. Spredte epsilon-verdier er en klassisk feilkilde.
- Samme inndata skal gi identisk G-kode, uansett antall tråder.

## 6. Arkitektur

```
┌──────────────── Qt 6-grensesnitt ────────────────┐
│ 3D-visning │ prosessliste │ operasjoner │ verktøy │
└───────────────────────┬──────────────────────────┘
                 Dokument og avhengighetsgraf
                 (angre, delvis omberegning)
      ┌──────────────┬──┴───────────┬──────────────┐
   Geometri      Verktøybaner    Simulering     Maskin
   OCCT, mesh    2D/3D/5-akset   tri-dexel      kinematikk
      └──────────────┴──────┬───────┴──────────────┘
                  Nøytral verktøybane (CL-data)
                            │
                  Postprosessor (Lua) → G-kode
                            │
              G-kode leses tilbake og kontrolleres
```

Fire regler:

1. **Kjernen kjenner ikke til Qt.** Alt skal kunne kjøres og testes fra kommandolinjen.
2. **OCCT bak vårt eget grensesnitt**, slik at Parasolid kan ta over senere.
3. **Verktøybaner er maskinnøytrale** til de når postprosessoren.
4. **Simuler den ferdige G-koden**, ikke bare den interne banen. Da fanger vi også feil i postprosessoren.

### Linux og Windows som likeverdige plattformer

Alle hovedvalgene (C++, Qt 6, OCCT, oneTBB, Clipper2, Manifold, CUDA) finnes på begge systemer. Likeverdig kvalitet krever likevel egne tiltak [V]:

| Område | Tiltak |
|---|---|
| Bygg | Samme CMake-oppsett og låste vcpkg-versjoner på begge |
| Kompilator | Clang på begge (clang-cl på Windows), pluss GCC og MSVC i CI |
| Testing | Hver endring må bestå alle tester på begge før den godtas |
| Like resultater | Samme del skal gi identisk G-kode. `sin`, `cos` og lignende kan avvike mellom systemenes mattebiblioteker, så vi bruker ett felles bibliotek der det påvirker resultatet |
| Tekst og filer | UTF-8 internt, `std::filesystem`, desimalpunktum uansett språkinnstilling, valgfri linjeslutt i G-kode |
| Skjerm | Test Wayland, X11 og Windows med ulik skalering og flere skjermer |
| Grafikkort | Test NVIDIA, AMD og Intel. Alt skal virke uten CUDA |
| Installasjon | Installasjonsprogram på Windows, AppImage eller Flatpak på Linux |

Målingene i kapittel 4 er bare gjort på Linux. Windows er ikke testet ennå.

## 7. Lisenser og patenter

Dette er ikke juridisk rådgivning.

| Komponent | Lisens | Følge |
|---|---|---|
| OCCT | [LGPL 2.1 med unntak](https://dev.opencascade.org/doc/overview/html/occt_public_license.html) | Lukket kode er mulig. Lenk dynamisk og oppgi bruken |
| Qt 6 | [LGPL eller kommersiell](https://www.qt.io/development/open-source-lgpl-obligations) | Lenk dynamisk. Noen moduler har andre vilkår |
| Clipper2 | Boost 1.0 | Fri bruk |
| Manifold | [Apache 2.0](https://github.com/elalish/manifold) | Fri bruk |
| OpenCAMLib, FreeCAD-adaptiv | LGPL | Kopiert kode forblir LGPL |
| Parasolid | Kommersiell | [60 dagers prøve](https://resources.sw.siemens.com/en-US/parasolid-free-evaluation). Fant ingen offentlig pris |

**Adaptiv grovfresing krever varsomhet:**

- De fem amerikanske TrueMill-patentene jeg sjekket, står som utløpt, blant annet [US7451013](https://patents.google.com/patent/US7451013B2/en) (mai 2025) og [US7577490](https://patents.google.com/patent/US7577490B2/en) (desember 2026) [K].
- Celeritives patent [US8295972](https://patents.google.com/patent/US8295972B2/en), «High performance milling», står som **aktivt til 23. juni 2030** [K]. Celeritive står bak VoluMill. Søsterpatentet US8880212 er også oppført som aktivt.
- Jeg har ikke kartlagt iMachining eller europeiske og norske patenter.

Ved salg bør en patentjurist vurdere algoritmen først. Vi bør heller ikke kopiere GibbsCAMs navn, ikoner eller skjermbilder.

## 8. Veikart

| Fase | Innhold | Ferdig når |
|---|---|---|
| 0 | Prosjektoppsett, CI, STEP-import, 3D-visning | En STEP-fil kan åpnes, roteres og få flater valgt, på både Linux og Windows |
| 1 | 2,5D: planfres, kontur, lomme, boring. Én postprosessor | En enkel del er frest riktig på en ekte maskin |
| 2 | Tri-dexel-simulering, kollisjon med holder, avviksvisning | Innlagte feil blir oppdaget automatisk |
| 3 | Adaptiv grovfresing, 3D parallell, waterline, restfresing | En formdel holder toleransen i simulering og måling |
| 4 | 3+2-akset og maskinsimulering | Flersidig del uten manuell omregning |
| 5 | 2-akset dreiing, deretter fres-dreiing | Dreid del med C-akse |
| 6 | 5-akset simultan, synkronisering av flere kanaler | Eget prosjekt i omfang |

Simuleringen kommer før 3D-strategiene med vilje. Den er testverktøyet for alt som følger.

## 9. Risiko

| Risiko | Tiltak |
|---|---|
| Kollisjon på ekte maskin | Simuler G-koden, tørrkjør over emnet, start i voks eller skum |
| OCCT svikter på vanskelige modeller | Verktøybaner regnes på kontrollert mesh, OCCT brukes til import og valg |
| Omfanget vokser | Hver fase skal gi et brukbart program |
| Postprosessorer er ulike per maskin | Begynn med én styring og kontroller mot kjente gode programmer |
| Patent på adaptiv fresing | Avklar før salg |

## 10. Hva jeg ikke fikk avklart

- Priser for Parasolid, ModuleWorks og MachineWorks.
- Uavhengig sammenligning av robusthet mellom OCCT og Parasolid.
- Ytelsen til full 5-akset tri-dexel på din maskin.
- Flere forskningsfunn er lest som sammendrag, ikke i fulltekst.
- GibbsCAM-manualene er eldre enn dagens versjon.

## 11. Dette trenger jeg fra deg

1. **Hvilken maskin og styring** skal vi støtte først (for eksempel Haas, Fanuc, Heidenhain, Siemens, LinuxCNC)?
2. **Eget bruk, åpen kildekode eller salg?** Det styrer lisens og patent.
3. **Fresing eller dreiing først?** Jeg anbefaler fresing.
4. **Har du en Windows-maskin å teste på?** CI fanger byggefeil og regnefeil, men ikke grafikk og brukeropplevelse.
