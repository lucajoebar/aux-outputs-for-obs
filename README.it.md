# OBS Aux Outputs

🇬🇧 [English version](README.md) · 🇮🇹 Italiano

Plugin per OBS Studio che trasforma ogni monitor o proiettore collegato al computer in un'**uscita aux indipendente**, come le uscite aux di un mixer video. Per ogni uscita scegli cosa mostrare (una scena, una singola fonte, il Program o il Preview di OBS) senza passare dai proiettori nativi di OBS e senza toccare ciò che sta andando in onda.

Funziona su **Windows** e **macOS**. Richiede OBS Studio **33.0 o superiore**: è compilato con OBS 33.0.1, e OBS rifiuta i plugin compilati per una versione più nuova della propria.

> **Lingua dell'interfaccia:** il plugin segue la lingua di OBS. Sono incluse inglese e italiano; per ogni altra lingua si usa l'inglese. Le traduzioni sono semplici file `.ini` in `data/locale`: aggiungere una lingua significa tradurre un solo file.

---

## Cosa fa

### Una barra per ogni monitor
Il pannello **Aux Outputs** contiene una barra per ogni monitor realmente collegato, ordinate da sinistra a destra secondo la posizione degli schermi. Con quattro uscite video avrai quattro barre, con due ne avrai due.

- Il monitor su cui si trova la finestra principale di OBS è **escluso** per evitare di coprire l'interfaccia per sbaglio. La casella *Includi il monitor su cui si trova OBS* lo aggiunge (utile per provare con un solo schermo).
- Il numero di barre **segue i monitor in tempo reale**: se colleghi o scolleghi un proiettore, il pannello si aggiorna da solo dopo circa mezzo secondo.

### Cosa contiene ogni barra
- **Thumbnail** a sinistra, con le proporzioni reali del monitor. Il bordo è grigio quando l'uscita è spenta e **rosso quando è in onda**. Il thumbnail mostra sempre la sorgente scelta, anche a uscita spenta, così puoi controllarla prima di mandarla. La frequenza con cui si aggiorna dipende dal selettore *Anteprime* del pannello (vedi sotto).
- **Titolo**: nome dell'uscita, nome e risoluzione del monitor (per esempio `AUX 2 · DELL U2723QE (3840×2160)`).
- **Menu della sorgente**, con queste voci:
  - *Nero*
  - *[OBS] Program*: la stessa immagine del Program di OBS, transizioni comprese
  - *[OBS] Preview*: il Preview in modalità Studio; fuori dalla modalità Studio mostra la scena corrente
  - *[Scena] …*: una qualsiasi scena (i gruppi sono esclusi)
  - *[Fonte] …*: una qualsiasi fonte con video (camere, acquisizioni, media, browser…)
- **Modalità di scala**, per quando la risoluzione del monitor è diversa da quella del canvas:
  - *Adatta (Fit)*: mantiene le proporzioni senza tagliare, con bande nere se serve
  - *Riempi (Fill)*: copre tutto lo schermo mantenendo le proporzioni, tagliando gli eccessi
  - *Estendi (Stretch)*: occupa tutto lo schermo deformando l'immagine
  - *1:1 Centro*: risoluzione nativa al centro, senza scala
- **Interruttore OFF / ON AIR**: apre o chiude l'uscita sul monitor.

Cambiare sorgente o modalità di scala si applica **subito**, anche con l'uscita in onda.

### Frequenza di aggiornamento dei thumbnail
Un unico selettore in cima al pannello, **Anteprime**, decide ogni quanto vengono ridisegnati tutti i thumbnail:

- *Statiche*: si aggiornano solo quando cambia qualcosa (sorgente, modalità di scala, ridimensionamento). Costo minimo.
- *1 Hz*: una volta al secondo (**predefinito**). Basta per verificare di aver scelto la cosa giusta.
- *5 Hz*: cinque volte al secondo.
- *Tempo reale*: a ogni frame di OBS. È l'opzione più pesante per la GPU, con un render extra della scena per ogni thumbnail a ogni frame.

Il bordo rosso/grigio si aggiorna sempre subito, qualunque sia la frequenza. L'impostazione è salvata nella scene collection e riguarda solo i thumbnail: le finestre di uscita sui monitor girano sempre in tempo reale.

### L'uscita sul monitor
Quando un aux è ON AIR, il plugin apre una finestra senza bordi che copre esattamente quel monitor, con il cursore nascosto e sfondo nero. La finestra è indipendente da Program e Preview: puoi mostrare su un proiettore una fonte che non è in onda.

- **Esc** sulla finestra spegne quell'uscita. Un aux spento con Esc non si riaccende da solo.
- Finché una fonte è assegnata a un aux, il plugin la tiene **attiva** (per esempio una webcam resta aperta e un video continua a scorrere), anche se non è in Program.

### Rinominare le uscite
**Doppio clic** su una barra per darle un nome (per esempio *Palco*, *Sala*, *Regia*). Lasciando il campo vuoto torna il nome predefinito `AUX n`. Il nome resta associato al monitor.

### Riconnessione dei monitor
- Se scolleghi un monitor con l'uscita accesa, l'uscita si spegne subito, senza fermare OBS.
- Quando lo ricolleghi, la barra ricompare con la stessa sorgente e modalità di scala e **l'uscita si riaccende da sola** se era in onda.
- I monitor sono riconosciuti per nome e numero di serie, quindi la configurazione resta valida anche se cambi porta o cavo.

### Salvataggio
Tutto viene salvato **nella scene collection** attiva: sorgente di ogni uscita, nome, modalità di scala, stato acceso e le due opzioni del pannello. Ogni collection ha quindi la sua configurazione aux.

- **Cambio di collection:** tornando a una collection, le uscite che erano accese si riaccendono.
- **Avvio di OBS:** di default le uscite partono **spente**, per evitare finestre a sorpresa sui proiettori. La casella *Attiva le uscite all'avvio di OBS* le riaccende all'avvio com'erano alla chiusura.
- **Sorgente eliminata o rinominata:** se elimini la scena o la fonte assegnata, l'uscita torna a nero. Se la rinomini, l'uscita la segue.

### Controllo remoto (Companion)
Il plugin si può pilotare da **Bitfocus Companion**, Stream Deck o qualsiasi client WebSocket tramite obs-websocket, integrato in OBS: scegliere la sorgente di ogni uscita, accenderle e spegnerle, cambiare la modalità di scala, leggere lo stato e ricevere un evento a ogni cambiamento. È disponibile un modulo Companion già pronto. Vedi [COMPANION.it.md](COMPANION.it.md).

---

## Installazione

### Con l'installer (consigliato)
Scarica dalla pagina **Releases** del progetto:
- **Windows:** `...-windows-x64-installer.exe`
- **macOS:** `...-macos-universal.pkg`

Gli installer **non sono firmati**:
- Windows mostra l'avviso SmartScreen: *Maggiori informazioni* e poi *Esegui comunque*.
- macOS blocca il doppio clic: tasto destro sul `.pkg` e *Apri*, oppure *Impostazioni di Sistema > Privacy e sicurezza > Apri comunque*.

Riavvia OBS e apri il pannello da **Visualizza > Pannelli > Aux Outputs** (in inglese *View > Docks*).

### A mano
- **Windows:** copia la cartella del plugin in `C:\ProgramData\obs-studio\plugins\obs-aux-outputs\` (contiene `bin\64bit\obs-aux-outputs.dll`).
- **macOS:** copia `obs-aux-outputs.plugin` in `~/Library/Application Support/obs-studio/plugins/`.

---

## Come si usa
1. Collega i proiettori e apri **Aux Outputs**.
2. Scegli una sorgente nel menu di ogni barra e controllala nel thumbnail.
3. Premi **OFF** per portare l'uscita in onda sul monitor.
4. Cambia sorgente quando vuoi: l'uscita si aggiorna all'istante.

---

## Limiti noti
- **Linux non è supportato** (per ora).
- **Solo video:** il plugin non gestisce l'audio.
- **Carico sulla scheda video:** ogni uscita ridisegna la scena in tempo reale, e lo stesso fanno i thumbnail in modalità *Tempo reale*. Con molte uscite e un canvas grande il carico sulla GPU cresce; abbassare la frequenza dei thumbnail lo riduce.
- **Fonti sempre attive:** una fonte assegnata a una barra resta attiva anche con l'uscita spenta, perché il thumbnail la mostra.
- **Nessun Take o transizione per aux:** il cambio di sorgente è un taglio netto.
- **Installer non firmati**, come descritto sopra.

## Idee per il futuro
Preview e Take per ogni aux, transizioni per aux, tasti rapidi (nero, freeze, copia Program), e hotkey di OBS.

---

## Problemi comuni
- **Non vedo il pannello:** riavvia OBS e controlla *Visualizza > Pannelli*. Se manca, verifica che OBS sia alla versione 33.0 o successiva. Se OBS è troppo vecchio per il plugin, nel log compare `compiled with newer libobs`.
- **Non vedo nessuna barra:** hai un solo monitor, oppure gli altri non sono riconosciuti dal sistema. Spunta *Includi il monitor su cui si trova OBS* per provare.
- **L'uscita è nera:** la sorgente scelta non esiste più o non ha ancora video. Riseleziona la sorgente dal menu.
- **Un'uscita non si riaccende all'avvio:** attiva *Attiva le uscite all'avvio di OBS*.
- **OBS si chiude da solo:** invia il file di log più recente (*Aiuto > File di log > Mostra file di log*).

---

## Compilare dai sorgenti
Il progetto parte da [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate).

```
cmake --preset windows-x64          # su macOS: cmake --preset macos
cmake --build --preset windows-x64 --config RelWithDebInfo
cmake --install build_x64 --config RelWithDebInfo --prefix release/RelWithDebInfo
```

Su Windows serve Visual Studio 2022 con il carico di lavoro C++; su macOS serve Xcode. Le dipendenze (OBS e Qt) vengono scaricate in automatico alla prima configurazione.

In alternativa, GitHub Actions compila tutto: a ogni commit sul branch `main` produce l'installer Windows e il pacchetto macOS, e un tag `v…` (per esempio `v0.3.0`) li allega a una release. La versione del tag deve coincidere con `version` in `buildspec.json`.

## Struttura del codice
- `src/plugin-main.cpp`: punto di ingresso del modulo, eventi di OBS e salvataggio nella scene collection
- `src/aux_dock.*`: il pannello, le barre e la gestione dei monitor
- `src/aux_output.*`: la finestra di uscita, il thumbnail e il rendering con le modalità di scala
- `src/aux_websocket.*`: controllo remoto tramite obs-websocket (vendor `obs-aux-outputs`); `src/obs-websocket-api.h` è l'header ufficiale di obs-websocket
- `data/locale/*.ini`: i testi dell'interfaccia (`en-US.ini` è la base e il ripiego, `it-IT.ini` la traduzione italiana)

## Licenza
Vedi il file `LICENSE` (GNU GPL v2, come il template di partenza).
