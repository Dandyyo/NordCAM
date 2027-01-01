# Grensesnittet

Alt utseende ligger på ett sted. Skal noe se annerledes ut, endres det der, ikke i vinduet som bruker det.

| Hva | Hvor |
|---|---|
| Farger, mørkt og lyst | `kDark` og `kLight` i `src/app/theme.cpp` |
| Knapper, felter, faner, menyer og lister | `resources/theme.qss` |
| Tallfelter | `NumberBoxes` i `src/app/theme.cpp`. Qt skjuler teksten i tallfelter uten piler når de får regler i `theme.qss`. |
| Vanlige ikoner | `resources/icons/`, fra Tabler Icons |
| Egne ikoner for geometri og bearbeiding | tegnespråket øverst i `uiIcon()` i `src/app/icons.cpp` |
| Skrift | `resources/fonts/`: Inter i vinduet, JetBrains Mono i NC-kode og koordinater |
| Logoen | `resources/logo/` |
| Fliser, paletter og papirkurv | `src/app/palette.cpp` |
| Vinduet som viser hvor langt utregningen er kommet | `src/app/progress_ui.cpp`. Koden som regner, melder fra med `tell()` i `src/core/progress.hpp`. |
| Valg i arbeidsområdet: lyseblått under musen og rosa når det er valgt | `src/app/viewer_pick.cpp` |
| Valglinjen, listen **På modellen** og navnene på flater, hull og kanter | `src/app/pick_ui.cpp` |

## Farger

Bruk `theme()` når noe males i koden, aldri en fast farge for flater, tekst eller streker:

```cpp
p.setPen(theme().text);
p.setBrush(theme().raised);
```

Flatene går fra `window` (bakerst) til `panel` og `raised`. `field` er der brukeren skriver. `accent` er det som er valgt, `go` er Do It, `warn` og `error` er varsler. Faste farger er bare for ting som har sin egen farge: metall, skjær, geometri og verktøybaner.

Arbeidsområdet er mørkt i begge temaene, fordi fargene på geometri og baner er laget for mørk bakgrunn.

## Utseende på et felt eller en knapp

`setLook(widget, "navn")` gir et utseende fra `theme.qss`: `heading`, `dim`, `note`, `warning`, `problem`, og for knapper `go`, `again` og `quiet`. Lag et nytt navn der i stedet for å bruke `setStyleSheet` i koden.

## Navn og ballonger

Alt i vinduet må si hva det er. Testen `everythingHasAName` feiler når en knapp eller et felt mangler navn, eller når en menylinje mangler forklaring.

- `iconButton(ikon, navn, forklaring)` gir begge deler. Ellers brukes `setToolTip` til navnet og `setBalloon` til forklaringen.
- `helpFor` i `palette.cpp` finner teksten som vises. Uten egen forklaring brukes navnet på raden og noe om hvordan feltet virker.
- Hvert tallfelt i en prosess skal si hva det måler, hvorfra, og om det er i radius eller på diameteren: `tells()` i `dialogs.cpp`, og `explainNumbers()` i `mill_form.cpp` for fresing. En test sier fra når noen mangler.
- Tallfelter lages med `unitBox()`, og hele tall med `WholeBox`, så de tar regnestykker. I tabeller leses tallet med `sumOf()`, og det gamle tallet blir stående når det ikke gir noe.
- En palett som ikke kan endre størrelse, får rullefelt når den er høyere enn skjermen. Det gjør `Palette` selv. Gi hver palett en plass med `place()`, ellers blir ikke plassen husket.
- Menyene har forklaringene i listen `about` i `MainWindow::buildMenus`.
- `sections()` deler knappene i en palett i grupper med små overskrifter.

## Bilder med mål

Bildene som forklarer tallene i et vindu, arver `MeasurePicture` (`measure_picture.hpp`): verktøyet i `tool_ui.cpp`, dreieprosessene i `turn_picture.cpp`, emnet i `dialogs.cpp` og chucken i `chuck_ui.cpp`.

- Tegn målene med `measure()`, `angle()`, `pointTo()` og `label()`, og gi hvert mål en nøkkel.
- Koble feltet til målet med `explains(felt, nøkkel)`. Da lyser målet mens feltet er i bruk, og et klikk på målet går til feltet.
- `shown()` og `placeOf()` er for testene. De sier hvilke mål som er i bildet, og hvor de står.

Tall som er regnet ut, og ikke skrevet av brukeren, vises grå i feltet. Tekster under feltene får `helpText()` når de forklarer, og utseendet `warning` når noe bør sees på.

## Lengder

Skriv aldri en lengde med ` mm` direkte. `len()` og `lenUnit()` i `src/app/units.hpp` gir tallet i enheten til dokumentet, og `unitBox(" mm", 3)` gir et felt som bytter enhet av seg selv. Verdien er alltid i millimeter.

## Nytt ikon

1. Finn det på [tabler.io/icons](https://tabler.io/icons) og last ned SVG-en (outline).
2. Legg den i `resources/icons/`. Behold `currentColor`, og sett `stroke-width` til `1.7`.
3. Gi den et navn i listen `files` i `uiIcon()`, og bruk `uiIcon("navn")`.

Ikonene tegnes på nytt i hver størrelse, så de er skarpe på alle skjermer. De får farge fra temaet, og `accent` når knappen er på. Ikoner for geometri og bearbeiding tegnes med tegnespråket, der store bokstaver er det som lages og små er det som var der fra før.

## Logoen

En N der skråstreken er et 35° vendeskjær som også er en kompassnål mot nord. Fargene er gull `#f5b921`, lyst stål `#e3e8ed` og den mørke flaten bak.

| Fil | Bruk |
|---|---|
| `nordcam.svg` | vinduet, fra 32 piksler |
| `nordcam-small.svg` | 16 og 24 piksler, uten hull og skygge |
| `nordcam.ico` | programfilen på Windows, 16 til 256 piksler. Lages på nytt fra SVG-ene når de endres. |
| `nordcam-text-dark.svg`, `nordcam-text-light.svg` | README, på mørk og lys bakgrunn. Teksten er Inter, gjort om til former. |

## Se på resultatet

```
tools/vindustest.sh                      # alle vindustestene, bilder i build/bilder/dark
tools/vindustest.sh -t light toolDialog  # bare én test, i lyst tema
```

Se på bildene i begge temaene når noe i vinduet er endret.

## Lisenser

| Ressurs | Lisens |
|---|---|
| [Tabler Icons](https://github.com/tabler/tabler-icons) 3.64 | MIT, `resources/icons/LICENSE` |
| [Inter](https://github.com/rsms/inter) 4.1 | SIL OFL 1.1, `resources/fonts/Inter-LICENSE.txt` |
| [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) 2.304 | SIL OFL 1.1, `resources/fonts/JetBrainsMono-LICENSE.txt` |

Lisensene tillater bruk og videre salg sammen med programmet. Lisensfilene må følge med.
