# NordCAM

CAM for dreiing på Mazak Integrex i-450H S, med arbeidsflyt etter mønster av GibbsCAM. Skrevet i C++23 for Linux og Windows. Grensesnittet finnes på norsk og engelsk.

**Tørrkjør alltid et nytt program på maskinen først.** Se begrensningene nederst.

## Arbeidsflyt

1. **Importer modell** (STEP, STL, IGES, BREP), eller tegn geometri i en arbeidsgruppe.
2. **Rett inn mot spindel** legger rotasjonsaksen på Z og fremre endeflate på Z0.
3. **Bruk som ferdig del**: en modell eller en arbeidsgruppe.
4. **Emne**: sylinder fra dokumentkontroll, en arbeidsgruppe eller en modell.
5. Velg et verktøy til høyre, trykk på en prosess (Grov, Kontur, Spor, Gjenge, Hull, Avstikk, Legg til G-kode), og trykk **Utfør**.
6. Spill av simuleringen nederst. **Lag modell** gjør det simulerte emnet til en ny modell.
7. **Post** skriver NC-programmet og åpner det i editoren du har valgt under Innstillinger.

### Geometri

- Punkt, linje, bue, sirkel og rektangel tegnes med klikk eller ved å skrive posisjonen.
- **Snitt av modell** henter snittet i det aktive planet, **Dreid omriss** henter formen rundt H-aksen, og **Fra valgte** henter enkeltkanter, flater og punkter.
- Et nytt koordinatsystem kan lages med tall, fra en flate eller fra tre punkter. Dobbeltklikk gjør det aktivt.
- **Flytt og roter** virker på modeller og geometri i alle akser, med eller uten kopier.

### Mus

Venstre velger, Ctrl + venstre legger til, midtknappen roterer, høyre flytter bildet, og hjulet zoomer. Høyreklikk avslutter tegning.

## Postprosessor

Postene er vanlige tekstfiler i `posts/`. Hver blokk er en mal slik koden skal se ut, og en blokk kan i stedet være en Lua-funksjon når noe er mer komplisert. Forklaringen står øverst i `posts/mazak-integrex-i450hs.lua`. Skriptet har ikke tilgang til filer eller systemet.

## Bygge

Linux trenger CMake, Ninja, Open CASCADE 7.9, Qt 6.7 eller nyere, Clipper2, Lua og GoogleTest:

    cmake --preset release && cmake --build --preset release
    ctest --test-dir build/release -j8
    build/release/src/app/nordcam

Windows bruker vcpkg og `--preset windows`. **Det er ikke prøvd ennå.**

`--preset sanitize` bygger med minnekontroll (ASan og UBSan). Egne modeller og NC-programmer til test ligger i `testdata/privat/`, som git ignorerer; testene som trenger dem hoppes over når de mangler.

## Begrensninger

- Verktøyholdere kontrolleres ikke for kollisjon. Skjæret og bearbeidingen kontrolleres mot emne og ferdig del.
- Gjenger vises ikke som fjernet materiale i simuleringen.
- Fresing er ikke laget ennå.
- Deler som ikke er runde, dreies til formen de dekker når de roterer (hull og fresinger regnes som fylte der noe av snittet har materiale).
