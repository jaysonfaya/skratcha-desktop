# SKRATCHA 1.1.0 auf dem MPC-Touchscreen (MPC 2.15, Controller-Modus) – JJ DA PLUG

Mit diesem Paket zeigt MPC 2.15 am PC die SKRATCHA-Oberfläche auf dem Touchscreen der MPC (z. B. MPC Live im
Controller-Modus), genau wie auf der Live III: Deck, Teller, Pads, Crossfader, Browser, LIVE, SC6000M, LERNEN, SETUP.
Du scratchst die Platte direkt mit dem Finger auf dem Teller.

Im ZIP:
- `JJ DA PLUG - VST - SKRATCHA\` → kommt nach `C:\ProgramData\Akai\MPC\Synths\`
  - `SKRATCHA.dll` (VST2, 64 Bit)
  - `version.xml`
  - `Plugin Skins\` (Oberfläche: TUI.json im Format von MPC 2.x und alle Bilder)
- `SKRATCHA FEED.dll` (optional, Effekt für LIVE; hat keine eigene Touch-Oberfläche)

## Installation (Schritt für Schritt)

1. MPC 2 **beenden**.
2. ZIP entpacken, z. B. nach `Downloads`. Dort liegt der Ordner `SKRATCHA 1.1.0 MPC2 Touchscreen`.
3. **PowerShell als Administrator** öffnen (Startmenü → „PowerShell“ → Rechtsklick → „Als Administrator ausführen“).
4. Diese Zeilen kopieren und einfügen. Sie legen zuerst eine Sicherung an und kopieren dann den Ordner:

```powershell
$src = "$env:USERPROFILE\Downloads\SKRATCHA 1.1.0 MPC2 Touchscreen"
$dst = "C:\ProgramData\Akai\MPC\Synths"
$bak = "$env:USERPROFILE\Documents\JJ DA PLUG\SKRATCHA\Sicherung vor 1.1.0"
New-Item -ItemType Directory -Force -Path $dst, $bak | Out-Null
if (Test-Path "$dst\JJ DA PLUG - VST - SKRATCHA") { Move-Item "$dst\JJ DA PLUG - VST - SKRATCHA" "$bak\" }
if (Test-Path "C:\Program Files\VSTPlugins\SKRATCHA.dll") { Move-Item "C:\Program Files\VSTPlugins\SKRATCHA.dll" "$bak\SKRATCHA-1.0.dll" }
Copy-Item -Recurse "$src\JJ DA PLUG - VST - SKRATCHA" "$dst\"
Get-ChildItem "$dst\JJ DA PLUG - VST - SKRATCHA"
```

   Am Ende siehst du `Plugin Skins`, `SKRATCHA.dll` und `version.xml`.
   Die alte `SKRATCHA.dll` aus 1.0 (falls sie in `C:\Program Files\VSTPlugins` lag) wird dabei in die Sicherung
   verschoben, damit MPC 2 SKRATCHA nicht zweimal findet. Hattest du sie in einem anderen VST-Ordner, verschiebe sie dort
   von Hand in die Sicherung. `SKRATCHA FEED.dll` bleibt, wo sie ist.
5. MPC 2 starten → **Preferences → Plugins**.
6. Bei den VST-Ordnern **Add** (Ordner hinzufügen) und `C:\ProgramData\Akai\MPC\Synths\JJ DA PLUG - VST - SKRATCHA` wählen.
7. **Rescan** drücken, warten bis der Scan fertig ist.
8. Neues Plugin-Programm → Plugin **SKRATCHA** (Hersteller JJ DA PLUG) laden.
9. Auf der MPC **Program Edit** öffnen (bzw. das Plugin-Fenster). Jetzt erscheint der Plattenspieler auf dem Touchscreen.

## Scratchen auf dem Touchscreen

- **Teller:** Finger auf den Teller legen und drehen. Die Platte folgt dem Finger. Finger weg: Nach 120 ms ohne Bewegung
  lässt die Hand los und der Motor fängt die Platte wieder auf.
- **Finger stillhalten:** Ein stehender Finger meldet nichts. Damit die Platte stehen bleibt, das **HOLD**-Pad halten (auf dem
  Screen oder auf den MPC-Pads) – das ist die Hand auf der Platte.
- **Cuts:** Crossfader auf dem Screen, oder das **CUT**-Pad – das ist schneller als jeder Fader.
- Wie auf der Live III gehen auch Q-Link „Scratch“ und das SC6000M.

Damit es so genau ist wie Touch Strip und SC6000M, merkt sich SKRATCHA für jeden Finger-Wert, **wann** er ankam, und
spielt die Bewegung in genau diesem Zeitabstand ab (statt Sprung pro Audioblock). Im Test mit einem simulierten Finger
(Baby Scratch, 2 Hz) liegt die Geschwindigkeit damit bei 30 Werten pro Sekunde auf etwa 10 % genau (vorher 189 %), bei
60 Werten auf 3–9 % (vorher 64 %), bei 120 Werten auf 2–8 % (vorher 30 %).

**Wie viele Werte schickt MPC 2 wirklich?** Das misst SKRATCHA selbst. Nach jedem Scratch steht in
`Dokumente\JJ DA PLUG\SKRATCHA\log.txt` eine Zeile wie

    TOUCH: 84 Werte in 1.40 s = 60 pro Sekunde, Abstand 12 bis 22 ms

Schick mir diese Zeilen, dann stimme ich es auf deine MPC ab.

## Zurück (Rückweg)

MPC 2 beenden, dann in PowerShell als Administrator:

```powershell
Remove-Item "C:\ProgramData\Akai\MPC\Synths\JJ DA PLUG - VST - SKRATCHA" -Recurse -Force
$bak = "$env:USERPROFILE\Documents\JJ DA PLUG\SKRATCHA\Sicherung vor 1.1.0"
if (Test-Path "$bak\SKRATCHA-1.0.dll") { Copy-Item "$bak\SKRATCHA-1.0.dll" "C:\Program Files\VSTPlugins\SKRATCHA.dll" }
```

Dann in MPC 2 unter Preferences → Plugins den Ordner wieder entfernen und Rescan. Projekte bleiben ladbar (gleiches
Speicherformat). Am System wird sonst nichts geändert.

## Gut zu wissen

- Nicht am echten Gerät getestet. Geprüft: die Oberfläche ist Element für Element identisch zur Live III (gleiche
  Bilder, gleiche Positionen), nur im älteren Dateiformat, das MPC 2.x liest.
- Falls MPC 2.15 den Teller nicht dreht, sondern wie einen normalen Regler hoch/runter zieht: kurz melden, dann baue ich
  einen Wisch-Streifen.
- VST2 nur für den eigenen Gebrauch. Nicht verkaufen.
