# Aux Outputs for OBS

🇬🇧 [English version](README.md) · 🇮🇹 Italiano

Plugin per OBS Studio che trasforma ogni monitor o proiettore collegato al computer in un'**uscita aux indipendente**, come le uscite aux di un mixer video. Per ogni uscita scegli cosa mostrare (una scena, una singola fonte, il Program o il Preview di OBS) senza passare dai proiettori nativi di OBS e senza toccare ciò che sta andando in onda.

Funziona su **Windows 10/11 (64 bit)** e **macOS 13 o successivo** (Apple Silicon e Intel). Richiede OBS Studio **33.0 o superiore**: è compilato con OBS 33.0.3, e OBS rifiuta i plugin compilati per una versione più nuova della propria (conta solo il numero principale, quindi va bene qualsiasi 33.0.x).

> Aux Outputs for OBS è un progetto indipendente, non realizzato né approvato dall'OBS Project. Fino alla versione 0.7 si chiamava *OBS Aux Outputs*.

> **Lingua dell'interfaccia:** il plugin segue la lingua di OBS. Sono incluse inglese e italiano; per ogni altra lingua si usa l'inglese. Le traduzioni sono semplici file `.ini` in `data/locale`: aggiungere una lingua significa tradurre un solo file.

---

## Cosa fa

### Una barra per ogni monitor
Il pannello **Aux Outputs** contiene una barra per ogni monitor realmente collegato, ordinate da sinistra a destra secondo la posizione degli schermi. Con quattro uscite video avrai quattro barre, con due ne avrai due.

- Il monitor su cui si trova la finestra principale di OBS è **escluso** per evitare di coprire l'interfaccia per sbaglio. L'opzione *Includi il monitor su cui si trova OBS*, nel menu **⚙** in cima al pannello, lo aggiunge (utile per provare con un solo schermo).
- Il numero di barre **segue i monitor in tempo reale**: se colleghi o scolleghi un proiettore, il pannello si aggiorna da solo dopo circa mezzo secondo.

### Cosa contiene ogni barra
- **Thumbnail** a sinistra, con le proporzioni reali del monitor. Il bordo è grigio quando l'uscita è spenta, **rosso quando è in onda** e **giallo durante la schermata di identificazione**. Il thumbnail mostra sempre la sorgente scelta, anche a uscita spenta, così puoi controllarla prima di mandarla. La frequenza con cui si aggiorna si sceglie nel menu **⚙** (vedi sotto).
- **Prima riga**: il titolo (nome dell'uscita, nome e risoluzione del monitor), che si accorcia con "…" quando il pannello è stretto (il testo completo compare passandoci sopra), poi i piccoli pulsanti **NDI**, **OMT**, **ID** e **lucchetto** e il menu **⋯**.
- **Seconda riga**: il menu della sorgente a tutta larghezza e l'interruttore **OFF / ON AIR**.
- **Menu ⋯** (anche con il clic destro sulla barra): *Scala*, *Risoluzione di rete*, *Rinomina…* e, per le uscite solo di rete, *Rimuovi…*.
- **Menu della sorgente**, con queste voci:
  - *Nero*
  - *[OBS] Program*: la stessa immagine del Program di OBS, transizioni comprese
  - *[OBS] Preview*: il Preview in modalità Studio; fuori dalla modalità Studio mostra la scena corrente
  - *[Scena] …*: una qualsiasi scena (i gruppi sono esclusi)
  - *[Fonte] …*: una qualsiasi fonte con video (camere, acquisizioni, media, browser…)
- **Scala** (nel menu ⋯), per quando la risoluzione del monitor è diversa da quella del canvas:
  - *Adatta (Fit)*: mantiene le proporzioni senza tagliare, con bande nere se serve
  - *Riempi (Fill)*: copre tutto lo schermo mantenendo le proporzioni, tagliando gli eccessi
  - *Estendi (Stretch)*: occupa tutto lo schermo deformando l'immagine
  - *1:1 Centro*: risoluzione nativa al centro, senza scala
- **Pulsante ID**: mostra su quell'uscita la schermata di identificazione e test (vedi sotto).
- **Pulsante con il lucchetto**: blocca l'uscita (vedi sotto).
- **Pulsanti NDI e OMT**: inviano l'uscita in rete (vedi sotto).
- **Interruttore OFF / ON AIR**: apre o chiude l'uscita sul monitor.

Cambiare sorgente o modalità di scala si applica **subito**, anche con l'uscita in onda.

### Frequenza di aggiornamento dei thumbnail
La voce **Thumbnail** del menu **⚙** decide ogni quanto vengono ridisegnati tutti i thumbnail:

- *Statiche*: si aggiornano solo quando cambia qualcosa (sorgente, modalità di scala, ridimensionamento). Costo minimo.
- *1 Hz*: una volta al secondo (**predefinito**). Basta per verificare di aver scelto la cosa giusta.
- *5 Hz*: cinque volte al secondo.
- *Tempo reale*: circa 30 volte al secondo. È l'opzione più impegnativa, con un render extra della scena e una piccola lettura dalla GPU per ogni thumbnail a ogni aggiornamento.

Il bordo rosso/grigio si aggiorna sempre subito, qualunque sia la frequenza. L'impostazione è salvata nella scene collection e riguarda solo i thumbnail: le finestre di uscita sui monitor girano sempre in tempo reale.

### L'uscita sul monitor
Quando un aux è ON AIR, il plugin apre una finestra senza bordi che copre esattamente quel monitor, con il cursore nascosto e sfondo nero. La finestra è indipendente da Program e Preview: puoi mostrare su un proiettore una fonte che non è in onda.

- **Esc** sulla finestra spegne quell'uscita. Un aux spento con Esc non si riaccende da solo.
- Finché una fonte è assegnata a un aux, il plugin la tiene **attiva** (per esempio una webcam resta aperta e un video continua a scorrere), anche se non è in Program.

### Rinominare le uscite
**Doppio clic** su una barra per darle un nome (per esempio *Palco*, *Sala*, *Regia*). Lasciando il campo vuoto torna il nome predefinito `AUX n`. Il nome resta associato al monitor ed è anche il nome dello stream NDI/OMT dell'uscita. Anche il clic destro sulla barra offre *Rinomina…*.

### Identificazione e schermata di test
Il pulsante **ID** di una barra, oppure **Identifica tutte le uscite** nel menu **⚙** (l'ingranaggio diventa giallo mentre le schermate sono accese), sostituisce l'immagine con una schermata di test disegnata alla risoluzione nativa del monitor:

- il numero dell'uscita in grande (`AUX 2`), il suo nome, il nome e la risoluzione del monitor, così vedi subito quale cavo va dove;
- una griglia, un bordo di 1 pixel con gli angoli marcati (devono vedersi tutti e quattro), un cerchio e una croce al centro per scoprire deformazioni e decentramenti, e le barre colore al 75%.

Un'uscita **spenta** si apre solo per il test e si richiude quando lo togli; un'uscita in onda torna alla sua sorgente. Spegnere l'uscita, o premere Esc sulla sua finestra, toglie anche il test.

### Bloccare un'uscita
Il **lucchetto** blocca un'uscita durante lo spettacolo: menu, scala, ID e ON AIR si disattivano, e Companion, snapshot, hotkey, *spegni tutte* e *identifica tutte* non la toccano. Un altro clic sul lucchetto la sblocca. Il blocco viene salvato nella scene collection.

### Snapshot
Uno **snapshot** registra con un nome lo stato di tutte le uscite (sorgente, modalità di scala, accesa o spenta), così un'intera configurazione si richiama con un clic, un tasto di Companion o una hotkey. La riga in cima al pannello ha l'elenco, il pulsante **Richiama** e il menu **Gestisci**, con *Salva come nuovo snapshot…*, *Aggiorna con lo stato attuale*, *Rinomina…* ed *Elimina…* (agiscono sullo snapshot scelto nell'elenco).

- Gli snapshot sono salvati nella **scene collection**, come il resto della configurazione.
- Un pallino (●) nell'elenco indica lo snapshot che corrisponde allo stato attuale delle uscite; sparisce appena cambi qualcosa a mano.
- Al richiamo **le uscite bloccate vengono saltate**. Un'uscita con il monitor scollegato riceve lo stato quando il monitor torna. Se una scena o fonte dello snapshot non esiste più, quell'uscita va a nero (una riga nel log di OBS lo segnala).
- Salvando con un nome già usato, o aggiornando, lo snapshot viene sostituito dopo una conferma.
- Rinominando, lo snapshot resta nella stessa posizione dell'elenco, quindi hotkey e pulsanti Companion che lo richiamano per posizione continuano a funzionare; un nome già usato da un altro snapshot viene rifiutato.

### Hotkey
In *Impostazioni > Tasti di scelta rapida* il plugin aggiunge, sotto *Aux Outputs*:

- **AUX 1–8**: in onda / spenta, e identificazione
- **Spegni tutte le uscite** e **Identifica tutte le uscite**
- **Richiama snapshot 1–10**, nell'ordine dell'elenco

Le uscite bloccate sono rispettate. Le combinazioni di tasti valgono per tutte le scene collection.

### Uscite di rete (NDI / OMT)
Ogni uscita può essere inviata anche in rete, con i pulsanti **NDI** e **OMT** della sua barra (verdi mentre inviano). Si può usare l'uno, l'altro o entrambi.

- Lo stream mostra esattamente quello che mostra l'uscita, schermata di identificazione compresa, al frame rate di OBS. La **risoluzione** si sceglie per ogni uscita in *⋯ > Risoluzione di rete*: come il canvas (predefinita), come il monitor, 3840×2160, 1920×1080, 1280×720, verticale 1080×1920 o 2160×3840, oppure una misura personalizzata. La sorgente si adatta con la scala dell'uscita; cambiarla non riavvia lo stream. Sotto la risoluzione del canvas il carico scende; sopra l'immagine viene solo ingrandita.
- Funziona **indipendentemente dal monitor**: anche con l'uscita spenta o con il monitor scollegato.
- **Nome in rete**: il nome dell'uscita (rinominala per dare allo stream un nome fisso), altrimenti `AUX n` / `NET n`. In rete compare come `COMPUTER (nome)`.
- **Audio**, come fa DistroAV: con *Program* il mix principale di OBS (traccia 1); con una fonte singola che ha audio (media, cattura, VLC…) l'audio di quella fonte; scene, *Preview* e *Nero* vanno senza audio.
- **NDI** viene inviato in NDI High Bandwidth e richiede il **runtime NDI** sul computer di OBS: installa [NDI Tools](https://ndi.video/tools/) (gratuito) e riavvia OBS. Se manca, attivando NDI compare un promemoria con il link per scaricarlo. NDI HX non è supportato.
- **OMT** (Open Media Transport, open source) non richiede niente: l'invio è compilato nel plugin, che quindi convive con il plugin OMT ufficiale (*omtplugin*). Su Intel e AMD serve un processore con istruzioni AVX2 (in pratica, dal 2013 in poi). Valgono le impostazioni comuni di OMT (porte e discovery server in `settings.xml`). Su Windows evita le lettere accentate nel nome dell'uscita: negli elenchi delle sorgenti OMT può non comparire.
- Finché **nessun ricevitore è collegato**, lo stream non usa GPU né CPU: disegno e codifica partono quando qualcuno si collega.
- Su Windows, la prima volta che parte uno stream il firewall può chiedere di autorizzare OBS: senza autorizzazione gli altri computer non vedono lo stream.

### Uscite solo di rete
**+ Aux di rete (NDI / OMT)**, in fondo al pannello, aggiunge un'uscita senza monitor chiamata `NET 1`, `NET 2`… (il numero non cambia mai). Ha sorgente, scala, ID (la schermata di test va in rete), blocco, NDI e OMT, ma non l'ON AIR. Clic destro sulla barra per rinominarla o rimuoverla. Le uscite solo di rete si salvano nella scene collection e fanno parte degli snapshot.

### Riconnessione dei monitor
- Se scolleghi un monitor con l'uscita accesa, l'uscita si spegne subito, senza fermare OBS.
- Quando lo ricolleghi, la barra ricompare con la stessa sorgente e modalità di scala e **l'uscita si riaccende da sola** se era in onda.
- I monitor sono riconosciuti per nome e numero di serie, quindi la configurazione resta valida anche se cambi porta o cavo.

### Salvataggio
Tutto viene salvato **nella scene collection** attiva: sorgente di ogni uscita, nome, modalità di scala, stato acceso e blocco, gli snapshot e le opzioni del pannello. Ogni collection ha quindi la sua configurazione aux. Solo le combinazioni delle hotkey sono comuni a tutte le collection.

- **Cambio di collection:** tornando a una collection, le uscite che erano accese si riaccendono.
- **Avvio di OBS:** di default le uscite partono **spente**, per evitare finestre a sorpresa sui proiettori. La casella *Attiva le uscite all'avvio di OBS* le riaccende all'avvio com'erano alla chiusura.
- **Sorgente eliminata o rinominata:** se elimini la scena o la fonte assegnata, l'uscita torna a nero. Se la rinomini, l'uscita la segue.

### Controllo remoto (Companion)
Il plugin si può pilotare da **Bitfocus Companion**, Stream Deck o qualsiasi client WebSocket tramite obs-websocket, integrato in OBS: scegliere la sorgente di ogni uscita, accenderle e spegnerle, cambiare la modalità di scala, mostrare la schermata di identificazione, bloccare le uscite, salvare e richiamare snapshot, leggere lo stato e ricevere un evento a ogni cambiamento. È disponibile un [modulo Companion](https://github.com/lucajoebar/companion-module-aux-outputs) già pronto. Vedi [COMPANION.it.md](COMPANION.it.md).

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

**Aggiornamento dalla 0.7 o precedenti** (quando il plugin si chiamava *OBS Aux Outputs*): gli installer tolgono da soli la vecchia copia (`obs-aux-outputs`) e le scorciatoie da tastiera vengono riprese. Uscite, snapshot e impostazioni restano, perché stanno nella scene collection e nella configurazione di OBS. Se l'avevi installato a mano, cancella tu la vecchia cartella `obs-aux-outputs` o `obs-aux-outputs.plugin`: con entrambi installati OBS caricherebbe il plugin due volte.

### A mano
- **Windows:** copia la cartella del plugin in `C:\ProgramData\obs-studio\plugins\aux-outputs-for-obs\` (contiene `aux-outputs-for-obs.dll` accanto alla cartella `data`: è il formato della Gestione plugin di OBS 33; il vecchio formato con `bin\64bit` viene segnato come *Legacy*).
- **macOS:** copia `aux-outputs-for-obs.plugin` in `~/Library/Application Support/obs-studio/plugins/` (lo stesso posto usato dall'installer, per l'utente corrente).

---

## Come si usa
1. Collega i proiettori e apri **Aux Outputs**.
2. Scegli **⚙ > Identifica tutte le uscite** per vedere quale proiettore è quale e controllare inquadratura e bordi; sceglilo di nuovo per finire.
3. Scegli una sorgente nel menu di ogni barra e controllala nel thumbnail.
4. Premi **OFF** per portare l'uscita in onda sul monitor.
5. Cambia sorgente quando vuoi: l'uscita si aggiorna all'istante.
6. Salva come **snapshot** le configurazioni che ti servono e blocca le uscite che non devono cambiare durante lo spettacolo.

---

## Limiti noti
- **Linux non è supportato** (per ora).
- **Audio solo sulle uscite di rete**, e non per le scene (vedi *Uscite di rete*); le uscite sui monitor sono solo video.
- **Carico sulla scheda video:** ogni uscita ridisegna la scena in tempo reale, e lo stesso fanno i thumbnail in modalità *Tempo reale*. Con molte uscite e un canvas grande il carico sulla GPU cresce; abbassare la frequenza dei thumbnail lo riduce.
- **Fonti sempre attive:** una fonte assegnata a una barra resta attiva anche con l'uscita spenta, perché il thumbnail la mostra.
- **Nessun Take o transizione per aux:** il cambio di sorgente è un taglio netto.
- **Installer non firmati**, come descritto sopra.

## Idee per il futuro
Preview e Take per ogni aux, transizioni per aux e freeze; una regione del canvas per ogni uscita (per esempio un canvas largo diviso su due proiettori); anteprime sui tasti di Companion.

---

## Problemi comuni
- **Non vedo il pannello:** riavvia OBS e controlla *Visualizza > Pannelli*. Se manca, verifica che OBS sia alla versione 33.0 o successiva. Se OBS è troppo vecchio per il plugin, nel log compare `compiled with newer libobs`.
- **Non vedo nessuna barra:** hai un solo monitor, oppure gli altri non sono riconosciuti dal sistema. Spunta *⚙ > Includi il monitor su cui si trova OBS* per provare.
- **L'uscita è nera:** la sorgente scelta non esiste più o non ha ancora video. Riseleziona la sorgente dal menu.
- **Un'uscita non si riaccende all'avvio:** attiva *Attiva le uscite all'avvio di OBS*.
- **Un'uscita ignora Companion, snapshot o hotkey:** è bloccata; sbloccala con il lucchetto.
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

In alternativa, GitHub Actions compila tutto: a ogni commit sul branch `main` produce l'installer Windows e il pacchetto macOS, e un tag `v…` (per esempio `v1.0.0`) li allega a una release stabile. Lanciando il workflow a mano con *Pubblica* si crea una pre-release, oppure una release stabile spuntando *Stabile*. La versione deve coincidere con `version` in `buildspec.json`.

## Struttura del codice
- `src/plugin-main.cpp`: punto di ingresso del modulo, eventi di OBS e salvataggio nella scene collection
- `src/aux_dock.*`: il pannello, la gestione dei monitor, gli snapshot, il salvataggio e le funzioni del controllo remoto
- `src/aux_bar.*`: una barra del pannello (sorgente, scala, identificazione, blocco, in onda)
- `src/aux_output.*`: la finestra di uscita, il thumbnail e il rendering con le modalità di scala
- `src/aux_pattern.*`: la schermata di identificazione e test
- `src/aux_hotkeys.*`: le hotkey di OBS
- `src/aux_common.*`: funzioni comuni (testi, elenchi delle sorgenti)
- `src/aux_net.*`: uscite di rete (NDI e OMT): cattura, audio e invio; in `src/ndi/` ci sono gli header pubblici dell'SDK NDI (MIT)
- `src/omt/`: il mittente OMT in C++, l'annuncio in rete e il codec VMX (MIT); `tests/` lo prova con il ricevitore ufficiale, senza OBS
- `src/aux_websocket.*`: controllo remoto tramite obs-websocket (vendor `obs-aux-outputs`); `src/obs-websocket-api.h` è l'header ufficiale di obs-websocket
- `data/locale/*.ini`: i testi dell'interfaccia (`en-US.ini` è la base e il ripiego, `it-IT.ini` la traduzione italiana)

## Licenza
Vedi il file `LICENSE` (GNU GPL v2, come il template di partenza).

L'invio OMT segue il protocollo di [Open Media Transport](https://github.com/openmediatransport) e contiene il suo codec VMX, libvmx (licenza MIT, inclusa in `data/OMT-LICENSE.txt`). NDI® è un marchio registrato di Vizrt NDI AB; il plugin usa il runtime NDI installato dall'utente e non lo include.
