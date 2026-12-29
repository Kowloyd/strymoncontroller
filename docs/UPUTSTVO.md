# Uputstvo

## Povezivanje

1. MIDI interfejs: izlaz na MIDI IN pedale. Za povratnu vezu i MIDI OUT pedale na ulaz interfejsa.
2. U plaginu otvori **MIDI SETTINGS**. Za svaku pedalu izaberi izlaz, ulaz i kanal (početno: TimeLine 2, BigSky 3). Isti kanal podesi i na pedali.
3. Na TimeLine-u u meniju GLOBLS uključi MIDI CC, MIDI patch change i **MIDIST** (MIDI Send State). Tada pri promjeni preseta javlja svoje vrijednosti.
4. Podesi **CC19 = 0 means**: klikni neku mašinu i pogledaj šta je pedala izabrala. Priručnik ne navodi taj redoslijed, pa ga treba jednom uskladiti.

Bez pedala: kao izlaz izaberi **Simulated pedal**.

## Logic Pro

Plagin je MIDI efekat i ide u **MIDI FX** slot softverskog instrumenta ili External Instrument kanala. Dva su načina slanja:

* **Direktno (preporučeno):** u MIDI SETTINGS izaberi port interfejsa. Plagin sam šalje objema pedalama.
* **Kroz Logic:** izaberi *Plugin MIDI output (host)* i na kanal stavi External Instrument sa svojim MIDI portom. Provjeri da li Logic čuva oba kanala; ako ne, koristi po jednu instancu za svaku pedalu.

Nijedan način još nije provjeren u Logicu.

## Značenje svjetala

| Svjetlo | Značenje |
|---|---|
| Zeleno, SYNCED | Pedala je sama javila ovu vrijednost |
| Žuto, PENDING | Poslato, ali nije potvrđeno |
| Prazan krug, UNKNOWN | Stvarna vrijednost nije poznata; umjesto broja stoji "?" |

Kod BigSky-ja je PENDING normalno stanje, jer njegov priručnik ne navodi automatsko javljanje vrijednosti.

## Stranice

* **TIMELINE / BIGSKY:** preset, mašina i svi parametri. Vide se samo parametri izabrane mašine. *Tell app what pedal shows* usklađuje plagin sa pedalom bez slanja.
* **SCENES:** 128 scena. Klik bira, dupli klik poziva. Scena pamti presete, poznate vrijednosti, makroe, morph i clock.
* **MORPH:** izaberi A i B, pa pomjeraj klizač. Mašine i liste se prebacuju, ne interpoliraju se.
* **MACROS:** osam makroa sa više odredišta, opsegom, inverzijom i krivom. *Learn MIDI CC* povezuje fizički kontroler.
* **LIBRARY:** tvoji nazivi i oznake za 200 + 300 mjesta, preseti plagina i snimljeni dumpovi. Nazivi se ne mogu pročitati iz pedale.
* **MIDI SETTINGS:** veze, clock, brzina slanja i monitor poruka.

Otvaranje projekta u DAW-u ništa ne šalje pedalama, osim ako uključiš *Send state when a project opens*.

## Ako nešto ne radi

| Problem | Provjeri |
|---|---|
| Pedala ne reaguje | Kanal, MIDI CC uključen u GLOBLS, izlaz izabran, OUT redovi u monitoru |
| Bira se pogrešna mašina | CC19 = 0 means |
| Nakon promjene preseta fale vrijednosti | Povećaj *Settling after preset* |
| Clock ne radi | Uključi *Send clock* i parametar MIDI Clock u samom presetu |
| Port se ne otvara | Drugi program ga koristi |
