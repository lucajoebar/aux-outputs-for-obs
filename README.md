# OBS Aux Outputs

Plugin per OBS Studio (30 o superiore): gestisce ogni uscita video fisicamente collegata alla macchina come un'uscita AUX indipendente di un mixer video fisico.

## Funzionalità principali
- **Monitor / Thumbnail Dinamico Live**: ogni barra AUX dispone di un piccolo monitor integrato che mostra in tempo reale a 60 FPS il feed video della sorgente assegnata, con cornice tally che si illumina di **rosso (ON AIR)** quando l'uscita è accesa e **grigia (Standby)** quando è spenta. L'aspect ratio del thumbnail segue la forma fisica reale del monitor collegato.
- **Assegnazione libera ad ogni AUX**: puoi inviare in modo indipendente qualsiasi **Scena**, **Fonte**, oppure **[OBS] Program** e **[OBS] Preview** (con commutazione dinamica in Studio Mode).
- **Regole di scaling per risoluzioni diverse dal Canvas**:
  - **Adatta (Fit)**: Scala mantenendo le proporzioni corrette, aggiungendo bande nere (letterbox/pillarbox) se l'aspect ratio differisce. Nessun taglio o distorsione.
  - **Riempi (Fill)**: Riempie interamente il monitor senza deformazioni ritagliando gli eccessi (zoom to fill). Ideale per schermi verticali o banner LED.
  - **Estendi (Stretch)**: Scala forzando l'immagine a occupare tutto lo schermo (anamorfico).
  - **1:1 Centro**: Nessun ridimensionamento; il segnale viene visualizzato pixel per pixel al centro del monitor.
- **Ridenominazione e controllo uscite**: doppio clic sul titolo dell'AUX per rinominarlo (es. `AUX 1 - LEDWALL`, `AUX 2 - REGIA`). Pulsante ON AIR / OFF individuale per ciascun monitor.
- **Stato all'avvio di OBS configurabile**: switch dedicato per decidere se riattivare automaticamente le uscite lasciate ON alla sessione precedente oppure farle partire sempre spente (OFF).
- **Hot-plug dei monitor**: rileva automaticamente monitor collegati o scollegati in tempo reale senza dover riavviare OBS.

## Come ottenere gli installer per Windows e macOS (GitHub Actions)
Il repository include un workflow GitHub Actions già configurato che compila automaticamente per:
- **Windows**: pacchetto installer Inno Setup `.exe` (x64) e file `.zip`.
- **macOS**: pacchetto installatore universale `.pkg` (Apple Silicon arm64 + Intel x86_64).

### Procedura:
1. Su [github.com](https://github.com) crea un repository **privato** o pubblico (es. `obs-aux-outputs`).
2. Fai il push o l'upload di tutto il contenuto di questa cartella, inclusa la cartella nascosta `.github`.
3. Vai nella scheda **Actions** del repository: la pipeline di compilazione si avvierà automaticamente.
4. Al termine della compilazione, clicca sulla build e scarica dalla sezione **Artifacts**:
   - `windows-installer`: contiene il file `...-installer.exe` pronto per Windows.
   - `macos-installer`: contiene il file `...-macos-universal.pkg` pronto per Mac.

## Installazione manuale degli installer generati
- **Windows**: Se SmartScreen mostra un avviso, seleziona *Ulteriori informazioni* > *Esegui comunque*.
- **macOS**: Clic con il tasto destro sul file `.pkg` > *Apri*, oppure consenti l'esecuzione da *Impostazioni di Sistema > Privacy e sicurezza*.
- Riavvia OBS: troverai il pannello in **Visualizza > Pannelli > Aux Outputs**.
