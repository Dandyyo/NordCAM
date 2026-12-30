# Slik legger GibbsCAM operasjoner på geometri og modeller

Oppslag for videre arbeid med NordCAM. Teksten er skrevet med egne ord etter å ha lest begge dokumentene i sin helhet 30. desember 2026. Manualene selv skal ikke inn i git.

## Kilder

- **04 Getting Started** (72 sider): <https://www.scribd.com/document/951947820/04-Getting-Started>
- **05 Geometry Creation** (64 sider): <https://www.scribd.com/document/951947818/05-Geometry-Creation>
- 08 Turning, om markører i dreiing: <https://bu.edu/epic/files/2023/01/08_Turning.pdf>

## Arbeidsmåten, og hvor den finnes i NordCAM

| GibbsCAM | NordCAM |
|---|---|
| Dobbeltklikk på tom prosessflis, velg type, velg verktøy, og dialogen åpnes | Det samme: `newProcess` og `chooseTool` |
| Dra et verktøy til flisen og velg typen etterpå | Dra verktøyet, og dobbeltklikk på flisen |
| Dra flere verktøy samtidig, også inn mellom to fliser | Det samme. Slipp på streken mellom flisene: `droppedBetween`, `makeRoom` |
| ALT gir verktøyet eller funksjonen til alle valgte fliser | Det samme |
| Do It i arbeidsområdet, i prosessdialogen og på høyreklikk | Det samme |
| Alle prosessene i listen brukes på samme form, og operasjonene lenkes | `Operation::link` og `Operation::step` |
| Flere former gir flere operasjoner | Det samme. Ett verktøy tar alle formene før neste prosess |
| Markører for start og slutt på formen; høyreklikk plasserer dem | Dra dem, eller høyreklikk på geometrien eller modellen |
| Konturen slutter ved sluttpunktet | `stopAtMarker` i `turning.cpp` |
| Direkte bearbeiding av solider, med «profiler» for dreiing | Velg modellen eller flater på den: `modelProfile`, `turnLines`, `cad::touched` |
| Dobbeltklikk på en operasjon henter prosesser, valg og markører tilbake | `openOperation` |

## Ikke laget ennå

- Startpunkt og sluttpunkt utenfor formen (forlengelse forbi enden). Start Z og Slutt Z kan skrives i prosessen.
- Offsetsirklene, som velger side av formen. Verktøytypen og tilnærmingen avgjør siden.
- «Move Start/End Point to» med et tall.
- Tilpassede prosessgrupper i valget av prosesstype.
