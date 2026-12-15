# SKRATCHA 1.3.0 auf dem MPC-Touchscreen (MPC 2.15, Controller-Modus) – JJ DA PLUG

Mit diesem Paket zeigt MPC 2.15 am PC die SKRATCHA-Oberfläche auf dem Touchscreen der MPC (z. B. MPC Live im
Controller-Modus), genau wie auf der Live III, und du scratchst die Platte mit dem Finger auf dem Teller.

Im ZIP:
- `JJ DA PLUG - VST - SKRATCHA\` = die **Oberfläche** (`version.xml` + `Plugin Skins\`) und darin `SKRATCHA.dll`.
  Die Oberfläche gehört nach `C:\ProgramData\Akai\MPC\Synths\`. MPC 2 findet sie dort über den Namen, egal wo die
  DLL liegt. Die DLL kommt in deinen VST2-Ordner (auf deinem Plugin-Laufwerk), den MPC 2 scannt.
- `SKRATCHA FEED.dll` (optional, Effekt für LIVE).

## Wie der Touch funktioniert

- Der Teller ist auf dem MPC-2-Screen ein **XY-Feld** (MPC 2.15 dreht den Drehregler-Teller der Live III nicht).
  SKRATCHA rechnet aus der Fingerposition den Winkel und dreht die Platte mit.
- Finger aufsetzen = die Platte wird gegriffen (springt nicht). Finger drehen = scratchen. Finger weg = nach 300 ms
  lässt die Hand los und der Motor läuft weiter (MPC 2 lässt beim Wischen manchmal bis 200 ms lang nichts hören).
  Platte festhalten: **HOLD**-Pad.
- In der Mitte des Tellers ist der Winkel ungenau: am Rand (auf dem Vinyl) drehen.
- MPC 2 schickt den Finger nur in Paketen (etwa alle 53 ms, 2–4 Punkte). SKRATCHA verteilt die Punkte wieder
  gleichmäßig. Dadurch läuft die Platte ruhig mit, etwa 60 ms hinter dem Finger. Fehlt ein Paket, läuft die
  Platte mit der letzten Fingergeschwindigkeit weiter, bis das nächste kommt.
- **Dreht die Platte falsch herum?** Leere Datei `touch-richtung-umdrehen.txt` in
  `Dokumente\JJ DA PLUG\SKRATCHA\` anlegen (bei OneDrive: `OneDrive\Dokumente\...`), SKRATCHA neu laden.
- Messung: Nach jedem Scratch steht in `Dokumente\JJ DA PLUG\SKRATCHA\log.txt` eine Zeile `TOUCH: ...`.

## Installation (Schritt für Schritt, PowerShell als Administrator, MPC 2 vorher schließen)

1. ZIP herunterladen (landet in `Downloads`).
2. Diese Zeilen einfügen (jede Zeile einzeln geht auch). Sie entpacken das ZIP und suchen deine bisherige
   SKRATCHA.dll auf dem Laufwerk:

```powershell
$v = "1.3.0"; $zip = "$env:USERPROFILE\Downloads\SKRATCHA-$v-MPC2-Touchscreen.zip"; $tmp = "$env:TEMP\SKRATCHA-$v"
$syn = "C:\ProgramData\Akai\MPC\Synths\JJ DA PLUG - VST - SKRATCHA"; $bak = "$env:USERPROFILE\Documents\JJ DA PLUG\SKRATCHA\Sicherung vor $v"
New-Item -ItemType Directory -Force -Path $bak | Out-Null; if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }; Expand-Archive $zip $tmp
$neu = Get-ChildItem $tmp -Recurse -Directory -Filter "JJ DA PLUG - VST - SKRATCHA" | Select-Object -First 1
$dll = Get-PSDrive -PSProvider FileSystem | ForEach-Object { Get-ChildItem $_.Root -Recurse -File -Filter "SKRATCHA.dll" -ErrorAction SilentlyContinue } | Where-Object { $_.FullName -notlike "$syn*" -and $_.FullName -notlike "$tmp*" -and $_.FullName -notlike "*Sicherung*" } | Select-Object -First 1
"DLL-Ziel: $($dll.FullName)"
```

3. Wenn bei „DLL-Ziel“ der richtige Pfad auf deinem Laufwerk steht, diese Zeilen einfügen. Alles Alte kommt vorher in
   die Sicherung:

```powershell
if (Test-Path $syn) { Copy-Item $syn "$bak\Oberflaeche-alt" -Recurse -Force; Remove-Item $syn -Recurse -Force }
Copy-Item $dll.FullName "$bak\SKRATCHA-alt.dll" -Force; $dll.FullName | Set-Content "$bak\pfad-der-dll.txt"
Copy-Item $neu.FullName "C:\ProgramData\Akai\MPC\Synths\" -Recurse; Move-Item "$syn\SKRATCHA.dll" $dll.FullName -Force
"Groesse: $((Get-Item $dll.FullName).Length)"; Get-ChildItem $syn | Select-Object Name
```

   Am Ende stehen im Oberflächen-Ordner nur `Plugin Skins` und `version.xml`.
4. MPC 2 starten → **Preferences → Plugins → Rescan** (wichtig: das Plugin hat zwei Parameter mehr).
5. SKRATCHA neu laden (Programm neu anlegen). In `log.txt` steht „SKRATCHA 1.3.0 geladen … Touchscreen-Modus“.
6. Auf DECK eine Platte antippen, START, dann am Rand des Tellers drehen.

## Zurück (Rückweg)

MPC 2 schließen, PowerShell als Administrator:

```powershell
$bak = "$env:USERPROFILE\Documents\JJ DA PLUG\SKRATCHA\Sicherung vor 1.3.0"; $syn = "C:\ProgramData\Akai\MPC\Synths\JJ DA PLUG - VST - SKRATCHA"
Copy-Item "$bak\SKRATCHA-alt.dll" (Get-Content "$bak\pfad-der-dll.txt") -Force
Remove-Item $syn -Recurse -Force; if (Test-Path "$bak\Oberflaeche-alt") { Copy-Item "$bak\Oberflaeche-alt" $syn -Recurse }
```

Dann in MPC 2 Rescan. Projekte bleiben ladbar (gleiches Speicherformat).

## Gut zu wissen

- Nicht am echten Gerät getestet. Geprüft: Oberfläche Element für Element wie auf der Live III; Finger auf dem
  XY-Feld scratcht die stehende Platte (VST2-Test wie MPC 2); Pakete wie bei MPC 2.15 (3 Punkte / 53 ms):
  Geschwindigkeitsfehler 16 % statt 240 % ohne die Verteilung, mit jedem 6. Paket verloren 43 % statt 250 %.
- VST2 nur für den eigenen Gebrauch. Nicht verkaufen.
