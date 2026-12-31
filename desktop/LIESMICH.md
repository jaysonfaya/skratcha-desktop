# SKRATCHA Desktop 1.7.0 – JJ DA PLUG

Zwei Scratch-Plattenspieler mit Battle-Crossfader, Browser, Scratch-Lehrer und Denon-SC6000M-Anbindung. Es ist dieselbe
Engine wie SKRATCHA 3.3.0 auf der MPC Live, hier als VST3, VST2 (für MPC 2), AU und Standalone. Dazu kommt
**SKRATCHA FEED**: ein Effekt für jede Spur, damit SKRATCHA sie aufnehmen oder live scratchen kann.

## Installation

**Windows**
- **MPC 2 (Software):** Beide Dateien aus `VST2 (MPC 2)` (`SKRATCHA.dll` und `SKRATCHA FEED.dll`) in deinen VST-Ordner
  kopieren, z. B. `C:\Program Files\VSTPlugins`. Das ist der Ordner, den MPC 2 unter *Preferences > Plugins* scannt.
  Danach in MPC 2 *Rescan* drücken.
- **MPC 2 mit Touchscreen (seit 1.1):** Statt der einzelnen DLL das Paket
  `SKRATCHA-1.3.0-MPC2-Touchscreen.zip` nehmen. Dann zeigt MPC 2.15 den Plattenspieler auf dem Touchscreen der MPC
  (Controller-Modus) und du scratchst mit dem Finger. Anleitung in dessen LIESMICH.
- **Ableton, FL Studio, Cubase, Bitwig, Reaper …:** `SKRATCHA.vst3` und `SKRATCHA FEED.vst3` aus `VST3` nach
  `C:\Program Files\Common Files\VST3` kopieren.
- **Standalone:** `Standalone\SKRATCHA.exe` direkt starten.

**macOS:** `SKRATCHA.vst3` und `SKRATCHA FEED.vst3` nach `~/Library/Audio/Plug-Ins/VST3`, die `.component`-Dateien (AU)
nach `~/Library/Audio/Plug-Ins/Components` und die `.vst`-Dateien (VST2) nach `~/Library/Audio/Plug-Ins/VST`. Die Dateien
sind ad hoc signiert. Beim ersten Öffnen eventuell Rechtsklick > Öffnen.

**Linux:** Die `.vst3`-Ordner nach `~/.vst3` kopieren.

Alte Versionen bleiben installierbar: Zum Zurückgehen einfach die alten Dateien wieder hineinkopieren. Am System wird
nichts geändert.

## Ordner

`Dokumente/JJ DA PLUG/SKRATCHA`
- `Content/Samples`: die mitgelieferten Platten (legt das Plugin beim ersten Start an)
- `My Samples`: deine eigenen Samples; `My Samples/SKRATCHA REC` enthält deine Aufnahmen (REC/GRAB, 24-Bit-WAV)
- `Presets`: deine Presets (`.skratcha`)
- `SKRATCHA MIDI LOG`: MIDI-Monitor-Mitschnitte und die Logs von MOTOR SUCHEN / BEFEHLE SUCHEN
- `log.txt`: bei Problemen mitschicken

## Bedienung

Der Bildschirm ist derselbe wie auf der MPC, mit denselben Reitern: DECK, BROWSER, LIVE, SC6000M, LERNEN/LEARN, SETUP,
INFO. Die Sprache stellst du unter SETUP um (DEUTSCH/ENGLISH).

**Mit der Maus:**
1. **Platte scratchen:** Mit gedrückter Maustaste auf der Platte im Kreis ziehen. Die Platte hält unter der Maus an und
   folgt ihr.
2. **Loslassen:** Der Motor greift die Platte wieder.
3. **Mausrad auf der Platte:** kurzer Schubs (Nudge).
4. **Knöpfe und Fader:** hoch/runter ziehen. Mit Shift geht es fein, ein Doppelklick setzt den Standardwert, und auch das
   Mausrad funktioniert.
5. **Browser (neu in 1.6):** Klick auf einen Sound = hören. Mit gedrückter Maustaste auf ein Pad ziehen = laden. Mausrad blättert.
   Songs mit vielen Schnipseln stehen nur einmal da, der Pfeil klappt sie auf. **PAD BEARBEITEN:** START und ENDE in der
   Wellenform des ganzen Songs schieben.
6. **START / STOP der DAW** startet und stoppt die Platte (abschaltbar: SETUP > MPC START/STOP). Ein Sample-Pad startet sie nicht mehr.
7. **TRACK MUTE in MPC 2:** wirkt auf Spuren, die mit SKRATCHA aufgenommen (REC) und danach einmal abgespielt wurden.

**Fenster:** Oben rechts `100 %` öffnet die Größen von 75 bis 200 %. Du kannst auch an der Ecke ziehen. `PRESETS` enthält
die Werks-Presets (INIT, die Lektionen, BATTLE TIGHT, 45 HYPE, DUSTY BELT) und deine eigenen; dort kannst du auch
speichern.

**MIDI (wie auf der MPC):** SKRATCHA auf eine Instrument-/MIDI-Spur laden.
- Pads ab C1 (36) oder C#1 (37), einstellbar unter SETUP: 1–8 Samples, 9 CUT, 10 HOLD, 11 CUE, 12 START, 13 DECK A,
  14 DECK B, 15 REVERSE, 16 SLIP.
- Pitch Bend = Touch Strip (Hand auf der Platte), Mod Wheel ebenso.

## Mit dem Handy scratchen

**Neu in 1.7:** Das Handy zeigt genau denselben Bildschirm wie das Plugin: DECK mit allen drei Ansichten und zehn Looks,
BROWSER mit Ziehen auf die Pads, LIVE, LERNEN, SETUP. Immer quer; hältst du das Handy hoch, liegt das Bild auf der Seite.
Mehrere Finger gleichzeitig gehen (Platte, CUT und Crossfader). CUT wirkt, solange der Finger drauf ist.

**Eine App für PC und MPC:** Unten rechts in der App steht, womit du gerade scratchst. Antippen zeigt alle SKRATCHAs im
Netz (MPC ab SKRATCHA 3.3). Beim ersten Wechsel fragt die App einmal nach dem Code des anderen Geräts.

1. Oben rechts auf **HANDY** tippen. Es ist sofort an. Fragt die Windows-Firewall, den Zugriff für **private Netzwerke** zulassen.
2. Den **QR-Code** mit der Handy-Kamera scannen. Handy und Computer müssen im selben Netz sein. Findet das Handy nichts, im
   Fenster eine andere Adresse antippen.
3. **Finger auf die Platte** = sie steht, bis du loslässt. Drehen = scratchen. Mit dem anderen Daumen **CUT** (halten) oder
   den Crossfader bedienen. Dazu Samples 1–8, START, CUE (lang halten = Cue setzen), REV, SLIP, 33/45, Deck A/B.
4. Als App: In Safari **Teilen > Zum Home-Bildschirm**. Der Code bleibt gleich, das Symbol geht also auch morgen noch.

**Am genauesten per Kabel:** iPhone per USB an den Computer, am iPhone den **persönlichen Hotspot** einschalten und im
HANDY-Fenster die Adresse **USB-KABEL / HOTSPOT** (172.20.10.x) antippen. Unter Windows braucht das den Apple-Treiber (iTunes
oder „Apple-Geräte“).

**So bleibt es genau:** Jede Fingerposition trägt die Uhrzeit des Handys. SKRATCHA spielt sie auf den Moment genau nach und
wartet nur so lange, wie dein Netz wirklich schwankt (oben am Handy in ms). CUT und Crossfader laufen im selben Takt wie die
Hand. Gemessen am PC mit nachgestelltem WLAN: Abweichung unter 0,2 Grad, 20 bis 36 ms vom Finger bis zum Plugin (dazu kommt der
Puffer deiner Soundkarte). Eine kleine Puffergröße in der DAW (128 oder 256) hilft.

**Sicherheit:** Nur Geräte im Heimnetz kommen durch, und nur mit dem 6-stelligen Code. Ausschalten: im HANDY-Fenster auf
„HANDY IST AN“ tippen.

Der runde Knopf oben (kleiner Plattenspieler) wechselt den Look: dieselben zehn Plattenspieler wie im Plugin, immer gleich
auf Handy und Plugin.

## Scratches als MIDI (neu in 1.5)

Oben auf **MIDI** tippen. Der letzte Take ist als Kurve zu sehen. **Das Feld mit der Maus in eine Spur der DAW ziehen**,
fertig. Der Take beginnt auf seinem Takt, wenn die DAW beim Scratchen lief. Die Spur muss SKRATCHA als Instrument haben.

Live aufnehmen in der MPC-Software 2.15, genau wie bei STRUMMA (Kanal 16):
1. In loopMIDI einen Port **SKRATCHA** anlegen und die MPC-Software neu starten. Gibt es ihn nicht, nimmt SKRATCHA den Port STRUMMA mit.
2. Preferences > MIDI / Sync: beim Eingang SKRATCHA **Track** einschalten. Den Ausgang aus lassen.
3. Auf der SKRATCHA-Spur: MIDI-Eingang **SKRATCHA**, Kanal **16**, Monitor an. Timing Correct aus. REC.
Das MIDI-Fenster zeigt mit 1, 2, 3, welcher Schritt noch fehlt.

In anderen DAWs ist der MIDI-Ausgang von SKRATCHA der Eingang der MIDI-Spur (Kanal 16 oder alle). Nur einen der beiden Wege benutzen.

| MIDI | Bedeutung |
|---|---|
| Note 96 | Hand auf der Platte, Länge = wie lange |
| Pitch Bend | Bewegung seit dem Zugreifen, ganzer Bereich = 2 Umdrehungen vor / zurück, gerade Linie = die Platte steht |
| CC 16 (+ 48 fein) | Stelle im Sample, an der die Hand zugreift (0 = Anfang, 127 = Ende) |
| Note 97 | CUT, Länge = wie lange stumm |
| CC 8 | Crossfader, 0 = A, 127 = B |
| Note 104–111 | Sample 1–8 |
| Note 98 / 99, 100 / 101 | Start / Stop, Deck A / Deck B |
| Note 102, 103, 114 | Cue, Reverse (Länge), Slip (Länge) |
| Note 112 / 113 | 33 / 45 |
| CC 14, CC 15 | Pitch (64 = Mitte), Volume |

Ein Take spielt immer auf den Samples, die gerade geladen sind. Quantisieren verschiebt die Hände gegen ihre Kurve.
MIDI von SKRATCHA auf der MPC und am PC ist gleich, Takes laufen auf beiden.

## Vocals suchen (neu in 1.5)

BROWSER > **VOCALS**: SKRATCHA durchsucht alle Laufwerke im Hintergrund nach Vocals, nach den Namen von Dateien und
Ordnern (Vocal, Vox, Acapella, Adlib, Rap ...). Beim nächsten Mal ist die Liste sofort da. NEU LESEN sucht noch einmal.
Mausrad oder Wischen blättert.

## Denon SC6000M

1. Das SC6000M per USB anschließen und in den Computer-Modus (MIDI) schalten.
2. SKRATCHA öffnet das Gerät direkt über die MIDI-Ports des Computers, egal wie die DAW eingestellt ist. Unter SC6000M
   steht **AUTO** auf an.
3. START auf Deck A: Der echte Motor läuft an. Nach etwa 2 Sekunden steht unter PLATTER
   **„MOTOR 33.3 U/MIN: TEMPO EXAKT“**. Ab dann ist der frei laufende Teller genau das Originaltempo.
4. Hand auf den Teller: Die Platte folgt dem Teller. Hand weg: SKRATCHAs Motor spielt sauber weiter.
5. **STRICH = OBEN:** den Strich am Teller nach oben drehen und tippen. Dann läuft das Label im Bild synchron mit.

**Windows:** Meist darf nur ein Programm einen MIDI-Port öffnen. Wenn die DAW das SC6000M schon belegt, steht das in
`log.txt` („belegt“). Dann in der DAW das SC6000M als MIDI-Ein- und Ausgang **abschalten**, damit SKRATCHA es selbst
öffnen kann. Andernfalls kommt der Teller nur über die Spur an, ohne Motor und LEDs.

## SKRATCHA FEED (LIVE)

1. **SKRATCHA FEED** als Insert-Effekt auf die Spur legen, die du scratchen willst (oder auf den Master).
2. Im FEED-Fenster einen Kanal wählen: **FEED 1–4**.
3. In SKRATCHA unter **LIVE** dieselbe Quelle wählen. Dann geht:
   - **REC:** bis 15 s aufnehmen
   - **GRAB:** die letzten 2/4/8 s auf die Platte legen
   - **LIVE:** die Spur selbst scratchen. Bei REPLACE spielt FEED den Scratch statt der Spur, bei ALWAYS DRY bleibt die
     Spur trocken.

FEED und SKRATCHA finden sich über gemeinsamen Speicher, auch zwischen zwei Programmen auf demselben Computer (z. B. FEED
in Ableton, SKRATCHA in MPC 2).

## Unterschiede zur MPC-Version
- Das Label dreht sich stufenlos mit der Bildrate des Fensters (statt 96 Stufen), auch wenn das SC6000M dreht.
- Scratchen mit der Maus, in MPC 2 auch mit dem Finger auf dem MPC-Touchscreen (Werte mit Ankunftszeit, gleichmäßig
  abgespielt; `log.txt` misst unter „TOUCH:“, wie oft MPC 2 meldet). Das Fenster ist skalierbar von 75 bis 200 %.
- SC6000M direkt über die MIDI-Ports, mit Zeitstempeln; die Hand-Erkennung nutzt den Takt des Geräts selbst
  (robust gegen MIDI-Jitter); steht der Teller still, hält er die Platte.
- Samplerate des Hosts (44,1 bis 192 kHz), Blöcke beliebiger Größe.
- Speicherformat: dasselbe wie auf der MPC (alle 287 Parameter, Slots, Cues, Pfade).

## Grenzen
- **SKRATCHA FEED** hat auf dem Desktop die ID `JJkF`, weil `JJsF` schon SUPA FILTA Desktop gehört.
- Noch nicht drin: Sidechain-Eingang als Quelle.
- VST2 nur für den eigenen Gebrauch (MPC 2 lädt unter Windows nur VST2). Nicht verkaufen.
- Geprüft mit automatischen Tests (VST3 bei 44,1/48/96 kHz und Blöcken bis 8192, VST2, emuliertes SC6000M). Am echten
  SC6000M, in MPC 2 und in einer DAW noch nicht getestet.

Schrift: Titillium Web (SIL Open Font License). Die mitgelieferten Platten sind gemeinfreie Aufnahmen (FDR 1941,
Armstrong 1969) bzw. selbst erzeugt.
