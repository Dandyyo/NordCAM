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
