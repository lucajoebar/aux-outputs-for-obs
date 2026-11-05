# OBS Aux Outputs

Plugin per OBS Studio (30 o superiore): una barra "aux" per ogni monitor collegato,
con menu scene/fonti e interruttore ON AIR. Le barre seguono i monitor disponibili.

## Come ottenere gli installer (nessuno strumento da installare)
1. Su github.com crea un repository **privato** (es. `obs-aux-outputs`).
2. Add file > Upload files: trascina TUTTO il contenuto di questa cartella,
   comprese le cartelle nascoste (`.github`). Su macOS premi Cmd+Shift+. nel
   Finder per vederle. Poi "Commit changes" sul branch main.
3. Apri la scheda **Actions**: la build parte da sola (circa 10-20 minuti).
4. A build verde, apri l'esecuzione e scarica dalla sezione **Artifacts**:
   - `...windows-x64...` -> contiene `...-installer.exe` (e uno zip)
   - `...macos-universal...` -> contiene il `.pkg`

## Installare (versioni non firmate)
- Windows: SmartScreen dice "Windows ha protetto il PC" -> Maggiori informazioni -> Esegui comunque.
- macOS: tasto destro sul .pkg -> Apri; oppure Impostazioni di Sistema >
  Privacy e sicurezza > "Apri comunque".
Poi riavvia OBS: Visualizza > Pannelli > Aux Outputs.

## Nuova versione
Cambia `version` in `buildspec.json` (modifica dal sito), poi commit: riparte la build.

## Note
- Linux non supportato per ora (il job è disattivato).
- `buildspec.json`: author, website ed email sono da personalizzare.
