# Controllo remoto (Bitfocus Companion / obs-websocket)

🇬🇧 [English version](COMPANION.md) · 🇮🇹 Italiano

Aux Outputs for OBS si può controllare a distanza tramite **obs-websocket**, il server WebSocket integrato in OBS Studio (il plugin richiede OBS 33.0 o superiore). Il plugin registra un *vendor* chiamato **`obs-aux-outputs`** (il nome non è cambiato con il nuovo nome del plugin, quindi i pulsanti esistenti continuano a funzionare) con alcune richieste e un evento. Qualsiasi client WebSocket può usarli; qui spieghiamo come usarli da **Bitfocus Companion** (Stream Deck e altre superfici di controllo).

## Configurazione
1. In OBS: *Strumenti > Impostazioni del server WebSocket*, attiva il server e annota la porta (di default 4455) e la password.
2. In Companion aggiungi una connessione con il modulo **OBS Studio** e inserisci indirizzo, porta e password.
3. Su un pulsante aggiungi l'azione **Custom Vendor Request** del modulo OBS e compila:
   - **Vendor name:** `obs-aux-outputs`
   - **Request type:** una delle richieste qui sotto
   - **Request data:** JSON valido, come negli esempi

Quando il plugin parte con obs-websocket disponibile, nel log di OBS compare una riga come `controllo remoto attivo (vendor obs-aux-outputs, API 1, plugin 1.0.0)`. Se invece compare `obs-websocket non disponibile`, attiva il server WebSocket o aggiorna OBS. Se non compare nessuna delle due, il plugin installato è stato compilato senza controllo remoto (versioni precedenti alla 0.7.0): aggiornalo.

## Come indicare un'uscita
Ogni richiesta che agisce su un'uscita la identifica con uno di questi campi:
- `"aux": 1`: la posizione della barra nel pannello: prima le uscite con monitor (`AUX 1`, `AUX 2`…, contate da sinistra), poi quelle solo di rete (`NET 1`, `NET 2`…). I numeri possono cambiare se colleghi o scolleghi monitor.
- `"screen": "<id>"`: l'identificatore stabile dell'uscita, restituito da `GetState`: l'id del monitor, oppure `net:1`, `net:2`… per le uscite solo di rete. Per installazioni fisse è la scelta migliore.

## Richieste

| Richiesta | Dati | Cosa fa |
|---|---|---|
| `GetInfo` | nessuno | Restituisce `pluginVersion`, `apiVersion` (oggi 1) e `features`: serve a verificare che il plugin ci sia e cosa sa fare |
| `GetState` | nessuno | Restituisce tutte le uscite, gli elenchi di scene e fonti e gli snapshot |
| `SetSource` | `aux` o `screen`, `source` | Sceglie cosa mostra l'uscita |
| `SetOnAir` | `aux` o `screen`, `onAir` facoltativo | Accende o spegne l'uscita; senza `onAir` inverte lo stato |
| `SetScaleMode` | `aux` o `screen`, `mode` | Imposta la modalità di scala |
| `AllOff` | nessuno | Spegne tutte le uscite non bloccate e toglie le schermate di identificazione |
| `SetIdentify` | `aux` o `screen`, `on` facoltativo | Mostra o toglie la schermata di identificazione e test; senza `on` inverte lo stato (1.0.0) |
| `SetLock` | `aux` o `screen`, `locked` facoltativo | Blocca o sblocca l'uscita; senza `locked` inverte lo stato (1.0.0) |
| `SaveSnapshot` | `name` | Salva con questo nome lo stato di tutte le uscite, sostituendo uno snapshot con lo stesso nome (1.0.0) |
| `RecallSnapshot` | `name` oppure `index` | Richiama uno snapshot; `index` conta da 1 nell'ordine dell'elenco (1.0.0) |
| `DeleteSnapshot` | `name` | Elimina uno snapshot (1.0.0) |
| `RenameSnapshot` | `name`, `newName` | Rinomina uno snapshot, che resta nella stessa posizione dell'elenco (1.0.0) |
| `SetNetworkResolution` | `aux` o `screen`, `resolution` (`"canvas"`, `"monitor"` oppure `"1920x1080"`) | Imposta la risoluzione dello stream NDI/OMT dell'uscita; lo stream non si interrompe (1.2.0) |
| `SetNetwork` | `aux` o `screen`, `protocol` (`"ndi"` o `"omt"`), `on` facoltativo | Invia l'uscita in NDI o OMT, o la ferma; senza `on` inverte lo stato. Errori: `NDI runtime not installed`, `OMT not supported by this CPU` (1.1.0) |

Un'uscita **bloccata** rifiuta `SetSource`, `SetOnAir`, `SetScaleMode` e l'accensione di `SetIdentify` con l'errore `Output locked`; `AllOff` e `RecallSnapshot` la saltano. Solo `SetLock` la cambia.

### Funzioni
`GetInfo` elenca in `features` cosa sa fare il plugin, per esempio `[{"name":"snapshots"}, …]`. I nomi sono `outputs`, `sources`, `onair`, `scale`, `alloff` (tutte le versioni) e `identify`, `lock`, `snapshots`, `hotkeys` (1.0.0), `ndi`, `omt` (1.1.0) e `netresolution` (1.2.0). Le nuove richieste si aggiungono come funzioni senza cambiare `apiVersion`, così un client lavora sia con plugin più vecchi sia con plugin più nuovi; `apiVersion` cambia solo se una richiesta esistente cambia in modo incompatibile. Il plugin 0.7.0 non manda `features`: vale come le prime cinque.

**`source`** è il nome esatto di una scena o fonte, oppure uno tra `"@program"`, `"@preview"` e `"@black"` (anche una stringa vuota significa nero).
**`mode`** è `"fit"`, `"fill"`, `"stretch"` oppure `"center"`.

Esempi di *Request data*:

```json
{"aux": 1, "source": "Camera 1"}
{"aux": 2, "source": "@program"}
{"aux": 3, "onAir": true}
{"aux": 3}
{"screen": "DELL U2723QE|ABC123", "source": "@black"}
{"aux": 1, "mode": "fill"}
{"aux": 2, "on": true}
{"aux": 2, "locked": true}
{"name": "Apertura"}
{"index": 1}
{"name": "Apertura", "newName": "Apertura - Atto 1"}
```

Ogni risposta contiene `"success": true`, oppure `"success": false` con un messaggio in `"error"` (per esempio `Aux not found`, `Source not found: …`, `Monitor not available`, `Output locked`, `Snapshot not found: …`, `Snapshot name already in use: …`).

### Risposta di `GetState`
```json
{
  "success": true,
  "auxes": [
    {
      "aux": 1,
      "screen": "DELL U2723QE|ABC123",
      "monitor": "DELL U2723QE",
      "resolution": "3840x2160",
      "name": "Palco",
      "source": "Camera 1",
      "sourceKind": "source",
      "scale": "fit",
      "onAir": true,
      "wantsOn": true,
      "monitorPresent": true,
      "identify": false,
      "locked": false,
      "virtual": false,
      "label": "AUX 1",
      "ndi": true,
      "omt": false,
      "streamName": "Palco",
      "netResolution": "canvas",
      "netWidth": 1920,
      "netHeight": 1080
    }
  ],
  "scenes":  [ {"name": "Scena 1"} ],
  "sources": [ {"name": "Camera 1"} ],
  "snapshots": [ {"name": "Apertura", "index": 1, "active": true} ],
  "lastSnapshot": "Apertura",
  "ndiAvailable": true,
  "omtAvailable": true
}
```
`sourceKind` è `black`, `program`, `preview`, `scene` oppure `source`. `wantsOn` è `true` quando l'uscita era accesa e aspetta il ritorno del suo monitor. Uno snapshot è `active` quando lo stato attuale di tutte le sue uscite coincide; `lastSnapshot` è l'ultimo richiamato o salvato. `identify`, `locked`, `snapshots` e `lastSnapshot` esistono dalla 1.0.0. `virtual` è `true` per le uscite solo di rete (`NET n`, `label` è il nome predefinito); `ndi`/`omt` dicono se l'uscita viene inviata con quel protocollo, con il nome in rete in `streamName`; `ndiAvailable` è `false` se sul computer di OBS manca il runtime NDI. Questi campi esistono dalla 1.1.0; `netResolution` (`canvas`, `monitor` o `LxA`) con le misure risultanti `netWidth`/`netHeight` dalla 1.2.0.

## Evento
`AuxStateChanged` viene emesso un attimo dopo **qualsiasi** cambiamento: anche se avviene dal pannello, quando cambiano i monitor e quando scene o fonti vengono aggiunte, rinominate o rimosse. I dati hanno la stessa forma della risposta di `GetState` (senza `success`).

Il modulo OBS di Companion mostra l'ultimo evento vendor nelle variabili `vendor_event_name`, `vendor_event_type` e `vendor_event_data`. Poiché ogni evento contiene lo stato completo, quelle variabili contengono sempre l'ultimo stato di tutte le uscite e si possono usare per costruire pulsanti che lo riflettono. È disponibile un modulo Companion già pronto ([companion-module-aux-outputs](https://github.com/lucajoebar/companion-module-aux-outputs), dalla 1.0.0 per snapshot, identificazione e blocco): offre azioni con menu a tendina, feedback, variabili e preset, così non devi scrivere le richieste a mano.

## Note
- Le richieste funzionano solo con OBS in esecuzione e il plugin caricato. Durante il cambio di scene collection il plugin spegne brevemente le uscite.
- Chi raggiunge il server WebSocket (e conosce la password) può cambiare cosa mostrano i tuoi proiettori. Tieni il server su una rete fidata e usa una password.
